package local.vicephone.companion;

import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.os.*;
import android.view.*;
import android.webkit.*;
import android.widget.*;
import java.util.ArrayList;
import java.io.*;
import java.nio.charset.StandardCharsets;
import org.json.JSONObject;

public final class Home extends Activity {
    private Updates updates;
    private static final String LAN="android.permission.ACCESS_LOCAL_NETWORK", NOTIFY="android.permission.POST_NOTIFICATIONS";
    static final String READ_WHATUP="local.vicephone.companion.READ_WHATUP";
    private WebView screen;
    private FrameLayout stack;
    private WhatUpReader reader;
    private void closeLens(){
        if(shown!=null&&shown.lens!=null)shown.lens.close();
    }
    private String pendingThread,pendingOwner,pendingTap;
    private void chatChrome(boolean open){
        if(stack!=null)stack.setBackgroundColor(open?WhatUpArt.PAPER:dark);
        if(screen!=null)screen.setImportantForAccessibility(open?View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS:View.IMPORTANT_FOR_ACCESSIBILITY_AUTO);
        View decor=getWindow().getDecorView();
        int flags=View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR|View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
        int now=decor.getSystemUiVisibility();
        decor.setSystemUiVisibility(open?now|flags:now&~flags);
        if(Build.VERSION.SDK_INT<35){
            getWindow().setStatusBarColor(open?WhatUpArt.PAPER:dark);
            getWindow().setNavigationBarColor(open?WhatUpArt.PAPER:dark);
        }
    }
    private void dismissReader(boolean controls){
        if(reader==null)return;
        boolean notes=reader.showingReminders();
        // Keep the list over the WebView until the destination has drawn.
        // Only the explicit Game controls button should expose the remote.
        if(!notes&&!controls&&screen!=null){
            screen.evaluateJavascript("window.vpExitChat?.()",null);
            return;
        }
        removeReader();
        if(notes){
            if(controls&&screen!=null)screen.evaluateJavascript("window.vpReminderControls?.()",null);
            return;
        }
        if(screen!=null)screen.evaluateJavascript("window.vpChatControls?.()",null);
    }
    private void removeReader(){
        stack.removeView(reader);reader=null;chatChrome(false);
    }
    private void readMessages(String thread){
        if(screen==null||stack==null||Link.active==null)return;
        if(reader==null){
            reader=new WhatUpReader(this,()->dismissReader(false),()->dismissReader(true),key->{
                if(screen!=null&&running)screen.evaluateJavascript("window.vpThread?.("+JSONObject.quote(key)+")",null);
            });
            stack.addView(reader,new FrameLayout.LayoutParams(-1,-1));chatChrome(true);
        }
        reader.open(Link.active.inbox,thread);
    }
    private int lastNotes=-2;
    private String pending;
    private EditText input;
    private Scanner scanner;
    private boolean running;
    private Link shown;
    private boolean ready,followLock,followApps,controlsLocked=true;
    private boolean asleep(){
        return !getSystemService(PowerManager.class).isInteractive()||
            getSystemService(KeyguardManager.class).isKeyguardLocked();
    }
    private void leave(boolean sleep){
        if(shown!=null&&shown==Link.active)shown.sync.leave(sleep,SystemClock.elapsedRealtime());
        shown=null;
    }
    private final BroadcastReceiver sleepReceiver=new BroadcastReceiver(){
        @Override public void onReceive(Context c,Intent intent){
            if(Intent.ACTION_SCREEN_OFF.equals(intent.getAction())&&asleep())leave(true);
        }
    };
    private int grace;
    final Handler handler=new Handler(Looper.getMainLooper());
    @Override public void onCreate(Bundle b){
        super.onCreate(b);
        updates=new Updates(this);
        if(Build.VERSION.SDK_INT>=33)getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
            android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,this::back);
        handle(getIntent());
    }
    @Override public void onNewIntent(Intent i){super.onNewIntent(i);handle(i);}
    @Override public void onStart(){
        super.onStart();
        registerReceiver(sleepReceiver,new IntentFilter(Intent.ACTION_SCREEN_OFF));
    }
    @Override public void onResume(){super.onResume();updates.resume();running=true;handler.post(pump);}
    @Override public void onPause(){updates.pause();closeLens();running=false;handler.removeCallbacks(pump);
        if(scanner!=null)pair(null);
        super.onPause();}
    @Override public void onStop(){
        unregisterReceiver(sleepReceiver);
        if(!isChangingConfigurations())leave(asleep());
        super.onStop();
    }
    @Override public void onDestroy(){clear();super.onDestroy();}
    @Override public void onBackPressed(){back();}
    private void back(){
        if(shown!=null&&shown.lens!=null){closeLens();return;}
        if(reader!=null){reader.back();return;}
        if(scanner!=null){pair(null);return;}
        WebView view=screen;
        if(view==null){finish();return;}
        // A game submenu doesn't add an entry to WebView's history. Repeated
        // system Back presses must still reach the current app panel.
        view.evaluateJavascript("window.vpBack ? window.vpBack() : false", handled->{
            if(screen==view&&running&&"false".equals(handled))moveTaskToBack(true);
        });
    }
    static int dark=Color.rgb(25,49,74);
    private void clear(){
        closeLens();
        if(reader!=null)chatChrome(false);
        ready=false;reader=null;stack=null;
        if(scanner!=null){scanner.close();scanner=null;}
        if(screen!=null){screen.destroy();screen=null;}
    }
    private void insets(View view){
        view.setOnApplyWindowInsetsListener((v,i)->{
            v.setPadding(i.getSystemWindowInsetLeft(),i.getSystemWindowInsetTop(),i.getSystemWindowInsetRight(),i.getSystemWindowInsetBottom());
            return i;
        });
    }
    private void handle(Intent i){
        if(i!=null&&READ_WHATUP.equals(i.getAction())){
            String key=i.getStringExtra("thread");
            pendingThread=key!=null&&key.matches("[0-9a-f]{8}")?key:"";
            pendingOwner=i.getStringExtra("owner");
            pendingTap=i.getStringExtra("messageTap");
            i.setAction(null);
        }
        if(Link.active!=null){if(screen==null)dashboard();return;}
        String link=null;
        if(i!=null && Intent.ACTION_VIEW.equals(i.getAction())&&i.getData()!=null&&"pair".equals(i.getData().getHost())){
            link=Link.validate(i.getStringExtra("session"));
        }
        if(link==null&&Link.validAddress(Trust.saved(this))&&hasNetworkPermission()){
            pending=null;begin();return;
        }
        pair(link);
    }
    private TextView label(String t,int size,LinearLayout content){
        TextView v=new TextView(this);v.setText(t);v.setTextSize(size);v.setTextColor(Color.WHITE);
        v.setPadding(0,20,0,20);content.addView(v);return v;
    }
    private Button button(String text,LinearLayout content,Runnable task){
        Button b=new Button(this);b.setText(text);b.setAllCaps(false);
        b.setTextSize(17);b.setMinHeight((int)(56*getResources().getDisplayMetrics().density));
        b.setTextColor(dark);b.setBackgroundTintList(android.content.res.ColorStateList.valueOf(Color.rgb(188,244,244)));
        content.addView(b,new LinearLayout.LayoutParams(-1,-2));b.setOnClickListener(v->task.run());return b;
    }
    private boolean hasNetworkPermission(){
        return Build.VERSION.SDK_INT<37||checkSelfPermission(LAN)==PackageManager.PERMISSION_GRANTED;
    }
    private void pair(String url){
        clear();
        ScrollView root=new ScrollView(this);root.setBackgroundColor(dark);insets(root);
        LinearLayout l=new LinearLayout(this);l.setOrientation(LinearLayout.VERTICAL);
        int dp=(int)(getResources().getDisplayMetrics().density*26);
        l.setPadding(dp,dp*2,dp,dp);root.addView(l);
        label("Vice Phone",36,l).setTextColor(Color.rgb(190,236,255));
        if(!Link.lastError.isEmpty())label(Link.lastError,16,l);
        input=null;pending=url;
        String pc=Trust.saved(this);
        if(url!=null){
            label("Pair with "+android.net.Uri.parse(url).getAuthority()+"?",24,l);
            label("Only connect to your gaming PC on a trusted network.",16,l);
            button("Connect",l,()->permissions(false));
            button("Cancel",l,()->pair(null));
        }else{
            if(pc!=null){
                label("Saved PC  ·  "+pc,19,l);
                button("Reconnect",l,()->{pending=null;permissions(false);});
                button("Forget PC",l,()->new AlertDialog.Builder(this).setTitle("Forget this PC?")
                   .setMessage("You’ll need to scan a new code to reconnect.")
                   .setPositiveButton("Forget",(d,n)->{Trust.forget(this);Link.lastError="";pair(null);})
                   .setNegativeButton("Cancel",null).show());
            }
            label(pc==null?"Pair once on your Wi-Fi":"Pair again",22,l);
            label("Press Alt + Home in the game to show the QR code. Scan it here. Next time, open Vice Phone and it will reconnect automatically.",17,l);
            button("Scan PC code",l,()->permissions(true));
            TextView alt=label("Paste a pairing link instead",16,l);alt.setTextColor(Color.rgb(180,237,255));
            LinearLayout extra=new LinearLayout(this);extra.setOrientation(LinearLayout.VERTICAL);
            extra.setVisibility(View.GONE);l.addView(extra);alt.setOnClickListener(v->extra.setVisibility(View.VISIBLE));
            input=new EditText(this);input.setSingleLine(true);input.setHint("Pairing link");input.setInputType(0x81);
            input.setSaveEnabled(false);extra.addView(input);
            button("Connect",extra,()->{
                pending=Link.validate(input.getText().toString());
                if(pending==null){input.setError("Paste the full QR link from a local PC.");return;}
                permissions(false);
            });
        }
        label("The app stays connected for game alerts until you disconnect. Camera images stay on your phone.",15,l)
            .setTextColor(Color.rgb(190,208,225));
        button("GitHub updates",l,updates::show);
        setContentView(root);
    }
    private void permissions(boolean scan){
        ArrayList<String> permissions=new ArrayList<>();
        if(!hasNetworkPermission())permissions.add(LAN);
        if(Build.VERSION.SDK_INT>=33&&checkSelfPermission(NOTIFY)!=PackageManager.PERMISSION_GRANTED)permissions.add(NOTIFY);
        if(scan&&checkSelfPermission(android.Manifest.permission.CAMERA)!=PackageManager.PERMISSION_GRANTED)
            permissions.add(android.Manifest.permission.CAMERA);
        if(!permissions.isEmpty())requestPermissions(permissions.toArray(new String[0]),scan?12:11);
        else if(scan)scan();else begin();
    }
    @Override public void onRequestPermissionsResult(int code,String[] perms,int[] result){
        super.onRequestPermissionsResult(code,perms,result);
        if(!hasNetworkPermission()){
            Link.lastError="Allow local network access to connect to your PC.";pair(pending);return;
        }
        if(code==12){
            if(checkSelfPermission(android.Manifest.permission.CAMERA)==PackageManager.PERMISSION_GRANTED)scan();
            else{Link.lastError="Allow the camera to scan, or paste a pairing link.";pair(null);}
        }else if(code==11)begin();
    }
    private void scan(){
        clear();
        LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(dark);insets(root);
        label("Scan your PC’s QR code",21,root).setGravity(Gravity.CENTER);
        FrameLayout stage=new FrameLayout(this);
        root.addView(stage,new LinearLayout.LayoutParams(-1,0,1));
        scanner=new Scanner(this,url->{
            if(url==null){Link.lastError="Camera unavailable. Paste the pairing link instead.";pair(null);return;}
            pending=url;begin();
        });
        stage.addView(scanner,new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER));
        button("Cancel",root,()->pair(null));setContentView(root);
    }
    private void begin(){
        if(!hasNetworkPermission()){pair(pending);return;}
        Intent i=new Intent(this,Link.class);
        if(pending==null)i.putExtra("resume",true);
        else i.putExtra("url",pending);
        startForegroundService(i);
        grace=40;pending=null;dashboard();
    }
    private String read(String path)throws IOException{
        try(InputStream s=getAssets().open(path); ByteArrayOutputStream o=new ByteArrayOutputStream()){
            byte[] buf=new byte[8192];int n;while((n=s.read(buf))>0)o.write(buf,0,n);
            return new String(o.toByteArray(),StandardCharsets.UTF_8);
        }
    }
    private void dashboard(){
        clear();
        FrameLayout root=new FrameLayout(this);root.setBackgroundColor(dark);insets(root);
        stack=root;screen=new WebView(this);root.addView(screen);setContentView(root);
        screen.setBackgroundColor(dark);
        WebSettings settings=screen.getSettings();
        settings.setAllowFileAccess(false);settings.setAllowContentAccess(false);settings.setBlockNetworkLoads(true);
        settings.setJavaScriptEnabled(true);settings.setDomStorageEnabled(true);
        screen.setWebViewClient(new WebViewClient(){
            @Override public boolean shouldOverrideUrlLoading(WebView w,WebResourceRequest r){return true;}
        });
        screen.addJavascriptInterface(new Controls(),"ViceAndroid");
        try {
            String css=read("phone.css").replace("/dusk.svg","data:image/svg+xml;base64,"+
                android.util.Base64.encodeToString(read("dusk.svg").getBytes(StandardCharsets.UTF_8),android.util.Base64.NO_WRAP));
            String html=read("index.html").replace("<link rel=\"stylesheet\" href=\"/phone.css\">","<style>"+css+"</style>")
                .replace("<script defer src=\"/phone.js\"></script>","").replace("</body>","<script>"+read("phone.js")+"</script></body>");
            lastNotes=-2;screen.loadDataWithBaseURL("https://vicephone.invalid/",html,"text/html","UTF-8",null);
        }catch(IOException e){Link.lastError="Missing dashboard assets";pair(null);}
    }
    public final class Controls {
        @JavascriptInterface public void updates(){handler.post(updates::show);}
        @JavascriptInterface public void lens(){
            handler.post(()->{
                if(!running||stack==null||reader!=null||shown==null||shown.lens!=null||asleep())return;
                if(!shown.lensReady()){
                    Toast.makeText(Home.this,controlsLocked?"Enable controls in Options":"Waiting for the camera bridge",Toast.LENGTH_SHORT).show();
                    return;
                }
                screen.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
                stack.addView(new Viewfinder(Home.this,shown,this::exitLens),new FrameLayout.LayoutParams(-1,-1));
            });
        }
        private void exitLens(){closeLens();}
        @JavascriptInterface public void reminders(){
            handler.post(()->{
                Link link=Link.active;
                if(link!=null&&link.inbox.offered)readMessages(WhatUpReader.NOTES);
            });
        }
        @JavascriptInterface public void readerHome(){
            handler.post(()->{
                WebView view=screen;
                WhatUpReader closing=reader;
                if(view==null||closing==null||closing.showingReminders())return;
                view.postVisualStateCallback(0,new WebView.VisualStateCallback(){
                    @Override public void onComplete(long id){
                        if(screen==view&&reader==closing&&!closing.showingReminders())removeReader();
                    }
                });
            });
        }
        @JavascriptInterface public void readerPage(String key){
            handler.post(()->{
                if(reader!=null&&shown!=null&&shown==Link.active&&key!=null)
                    reader.reflect(shown.inbox,key);
            });
        }
        @JavascriptInterface public void readerNotice(){
            handler.post(()->{if(reader!=null&&running)
                Toast.makeText(Home.this,"Game selection unconfirmed. Use Game controls.",Toast.LENGTH_SHORT).show();});
        }
        @JavascriptInterface public boolean inbox(){
            Link link=Link.active;
            if(link==null||!link.inbox.offered)return false;
            handler.post(()->{if(Link.active==link)readMessages("");});
            return true;
        }
        @JavascriptInterface public void lock(boolean locked){handler.post(()->{
            controlsLocked=locked;
            Link l=Link.active;if(l!=null)l.lock(locked);
        });}
        @JavascriptInterface public void follow(boolean sleep,boolean apps){handler.post(()->{
            followLock=sleep;followApps=apps;ready=true;
            if(shown!=null)shown.sync.configure(sleep,apps);
        });}
        @JavascriptInterface public void send(String action){Link l=Link.active;if(l!=null)l.send(action);}
        @JavascriptInterface public void stop(){handler.post(()->{grace=0;stopService(new Intent(Home.this,Link.class));});}
        @JavascriptInterface public void test(){
            handler.post(()->{
                NotificationManager manager=getSystemService(NotificationManager.class);
                NotificationChannel test=manager.getNotificationChannel("test");
                if(!manager.areNotificationsEnabled()){
                    startActivity(new Intent(android.provider.Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(android.provider.Settings.EXTRA_APP_PACKAGE,getPackageName()));
                }else if(test!=null&&test.getImportance()==NotificationManager.IMPORTANCE_NONE){
                    startActivity(new Intent(android.provider.Settings.ACTION_CHANNEL_NOTIFICATION_SETTINGS)
                        .putExtra(android.provider.Settings.EXTRA_APP_PACKAGE,getPackageName())
                        .putExtra(android.provider.Settings.EXTRA_CHANNEL_ID,"test"));
                }else if(Link.active!=null){
                    Link.active.testAlert();
                    handler.postDelayed(()->{
                        boolean visible=false;
                        for(android.service.notification.StatusBarNotification n:manager.getActiveNotifications()){
                            if(n.getId()==8){visible=true;break;}
                        }
                        Toast.makeText(Home.this,visible?"Test posted. Check the notification shade.":"No test alert found. Check notification settings.",Toast.LENGTH_SHORT).show();
                    },450);
                }else Toast.makeText(Home.this,"Connect to the PC first.",Toast.LENGTH_SHORT).show();
            });
        }
    }
    private final Runnable pump=new Runnable(){
        public void run(){
            if(!running)return;
            if(screen!=null){
                Link link=Link.active;
                if(link==null&&grace--<=0){pair(null);}
                else if(link!=null){
                    grace=0;
                    // Closing a permission prompt or rotating the phone is not a new visit.
                    if(ready&&shown!=link&&hasWindowFocus()&&!asleep()){
                        shown=link;
                        link.lock(controlsLocked);
                        link.sync.configure(followLock,followApps);
                        link.sync.enter(SystemClock.elapsedRealtime());
                    }
                    boolean followMessage=false;
                    String followThread=pendingThread;
                    if(pendingThread!=null&&link.inbox.offered&&ready&&shown==link&&hasWindowFocus()&&!asleep()){
                        followMessage=link.takeMessageTap(pendingTap,pendingOwner)&&followApps&&!controlsLocked;
                        if(followMessage)link.sync.messageTap(SystemClock.elapsedRealtime());
                        readMessages(link.inbox.owner.isEmpty()||link.inbox.owner.equals(pendingOwner)?pendingThread:"");
                        pendingThread=pendingOwner=pendingTap=null;
                    }
                    if(reader!=null)reader.refresh(link.inbox);
                    int notes=link.inbox.reminders==null?-1:link.inbox.reminders.size();
                    if(ready&&notes!=lastNotes){
                        lastNotes=notes;
                        screen.evaluateJavascript("window.vpNotes?.("+notes+")",null);
                    }
                    String reply=link.reply;link.reply=null;
                    if(reply!=null)deliver(reply);
                    String status=link.snapshot;
                    deliver(status!=null?status:"{\"live\":false,\"connecting\":true}");
                    if(followMessage)screen.evaluateJavascript("window.vpMessageTap?.("+JSONObject.quote(followThread)+")",null);
                }
            }
            handler.postDelayed(this,100);
        }
    };
    void deliver(String json){
        screen.evaluateJavascript("window.vpUpdate && window.vpUpdate("+JSONObject.quote(json)+")",null);
    }
}
