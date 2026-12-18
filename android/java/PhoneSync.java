package local.vicephone.companion;

// All events run on Link's main thread. A change of visibility arms a single
// request, never a standing instruction to keep the game phone open or closed.
final class PhoneSync {
    private boolean followLock,followApps,visible,leftLocked,firstVisit=true;
    private boolean wantOpen,wantClose,returning,owned,untouched;
    private long after,deadline,openedAt,openUntil,quietUntil;
    private boolean lastPhone;

    void configure(boolean screen,boolean apps){
        if(screen==followLock&&apps==followApps)return;
        followLock=screen;
        followApps=apps;
        cancel();
    }
    void enter(long now){
        if(visible)return;
        visible=true;
        cancel();
        wantOpen=leftLocked?followLock:followApps;
        leftLocked=false;
        // A fresh packet may already be queued on the UI thread when the
        // dashboard gains focus. Cold WebView startup can delay the next one.
        after=0;
        deadline=now+(firstVisit?10000:5000);
        firstVisit=false;
    }
    // A notification tap can also arrive while Home is already visible.
    // Coalesce it with any pending foreground open on the next PC sample.
    void messageTap(long now){
        if(!visible||!followApps||expectingOpen(now))return;
        cancel();
        wantOpen=true;
        after=now;
        deadline=now+3500;
    }
    void leave(boolean screenOff,long now){
        if(!visible)return;
        visible=false;
        leftLocked=screenOff;
        cancel();
        wantClose=(screenOff?followLock:followApps)&&(owned||now<openUntil);
        after=now+350;
        deadline=now+4500;
    }
    private void cancel(){
        wantOpen=wantClose=returning=false;
    }
    void reset(){
        cancel();
        owned=untouched=lastPhone=false;
        openUntil=quietUntil=0;
    }
    private void opening(long now){
        openUntil=now+3600;
        untouched=true;
    }
    // A user action always takes priority. A shortcut can open the phone too.
    void manual(String action,long now){
        cancel();
        quietUntil=now+750;
        if("open".equals(action))opening(now);
        else if("answer".equals(action)||"accept".equals(action)||"decline".equals(action)){
            reset();
        }else if(!"left".equals(action)&&!"right".equals(action)&&
                 !"up".equals(action)&&!"down".equals(action))untouched=false;
    }
    boolean expectingOpen(long now){return now<openUntil;}
    // Called only for new PC samples. Never close a phone the player opened
    // independently or one that survived a disconnect, focus loss or call.
    String sample(long now,boolean canAct,Boolean phone,Boolean grid,boolean gridReady,boolean busy){
        if(!canAct||phone==null){reset();return null;}
        if(phone&&!lastPhone){
            owned=expectingOpen(now);
            openedAt=now;
            openUntil=0;
        }else if(!phone&&lastPhone){
            owned=untouched=false;
            openUntil=0;
            wantClose=false;
        }
        lastPhone=phone;
        if(now>deadline)cancel();
        if(wantOpen&&phone)wantOpen=false;
        if(busy||now<after||now<quietUntil)return null;
        if(wantOpen){
            wantOpen=false;
            if(expectingOpen(now))return null;
            opening(now);
            return "open";
        }
        if(!wantClose||!owned||!phone)return null;
        // An app can contain further submenus. Go back one level, then wait
        // for explicit grid feedback before a final Back. Never guess depth.
        if(Boolean.FALSE.equals(grid)){
            untouched=false;
            if(returning)return null;
            returning=true;
            after=now+750;
            return "back";
        }
        if(!Boolean.TRUE.equals(grid)&&!gridReady&&
            !(untouched&&!returning&&now-openedAt>=3100))return null;
        cancel();
        return "back";
    }
}
