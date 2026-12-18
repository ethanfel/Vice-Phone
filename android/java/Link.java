package local.vicephone.companion;

import android.app.*;
import android.content.*;
import android.media.AudioAttributes;
import android.media.RingtoneManager;
import android.os.*;
import java.util.regex.*;
import java.util.concurrent.TimeUnit;
import java.net.Proxy;
import okhttp3.*;
import org.json.*;

public final class Link extends Service {
    static final String STOP="end", CHANNEL="connection";
    static volatile Link active;
    static String lastError="";
    static final Pattern URL=Pattern.compile("http://((?:[0-9]{1,3}\\.){3}[0-9]{1,3}):([0-9]{4,5})/#([0-9a-f]{32})");
    static String validate(String raw) {
        if(raw==null)return null;
        Matcher m=URL.matcher(raw.trim());
        if (!m.matches())return null;
        String[] parts=m.group(1).split("\\.");
        int a=Integer.parseInt(parts[0]),b=Integer.parseInt(parts[1]),port=Integer.parseInt(m.group(2));
        if(port<1024||port>65535||!(a==10||a==192&&b==168||a==172&&b>=16&&b<=31))return null;
        for(String p:parts)if(Integer.parseInt(p)>255||(p.startsWith("0")&&p.length()>1))return null;
        return m.group();
    }
    static boolean validAddress(String value){
        return value!=null&&validate("http://"+value+"/#00000000000000000000000000000000")!=null;
    }
    final Handler handler=new Handler(Looper.getMainLooper());
    final OkHttpClient client=new OkHttpClient.Builder().proxy(Proxy.NO_PROXY).followRedirects(false)
        .followSslRedirects(false).connectTimeout(4,TimeUnit.SECONDS).pingInterval(5,TimeUnit.SECONDS).build();
    private WebSocket socket;
    private String address,token;
    private Trust trust;
    private Discovery discovery;
    Viewfinder lens;
    int cameraState=-1;
    private boolean previewAvailable;
    String viewState="";
    boolean previewReady(){return previewAvailable;}
    boolean gamePhoneOpen(){return Boolean.TRUE.equals(phone);}
    boolean lensReady(){return active==this&&connected&&authenticated&&!locked&&cameraState>=0;}
    void pose(String msg){if(lensReady()&&socket.queueSize()<1024)transmit(msg);}
    private boolean authenticated;
    private long started;
    private int retry=1;
    private NotificationManager manager;
    private boolean baseline=false,arrived=false;
    private String waypoint="";
    private Boolean phone;
    final PhoneSync sync=new PhoneSync();
    final WhatUpAlerts whatUp=new WhatUpAlerts();
    final WhatUpInbox inbox=new WhatUpInbox();
    // Home also accepts external pairing intents. Only our own current
    // notification may request game input, once, in the same session.
    private String notificationTap;
    private void clearMessageAlert(){
        notificationTap=null;
        manager.cancel(12);
    }
    boolean takeMessageTap(String tap,String owner){
        if(tap==null||!tap.equals(notificationTap))return false;
        notificationTap=null;
        return connected&&authenticated&&canAct&&!locked&&lens==null&&
            (call.isEmpty()||"idle".equals(call))&&SystemClock.elapsedRealtime()-received<1100&&
            !inbox.owner.isEmpty()&&inbox.owner.equals(owner);
    }
    private boolean autoReply;
    private long autoAck=-1;
    private int manualReplies;
    private long lostAt=0, lastAlert=0;
    volatile String snapshot,reply;
    private boolean connected=false, canAct=false, locked=true;
    private String call="";
    private static final int CALL_NOTIFICATION=5;
    private final Runnable expireCall=()->clearCall();
    private void clearCall(){
        handler.removeCallbacks(expireCall);
        if("ringing".equals(call))manager.cancel(CALL_NOTIFICATION);
        call="";
    }
    private void callAlert(){
        if(!manager.areNotificationsEnabled())return;
        Notification.Builder n=note("calls","In-game call","Check the call on your PC")
            .setCategory(Notification.CATEGORY_CALL).setOnlyAlertOnce(true).setTimeoutAfter(30000);
        if(canAct&&!locked)n.addAction(button(23,"answerRinging","Answer"));
        manager.notify(CALL_NOTIFICATION,n.build());
    }
    private void updateCall(String next){
        if(!call.equals(next)){
            clearCall();
            call=next;
            if("ringing".equals(call)){
                manager.cancel(2);
                callAlert();
            }
            manager.notify(1,connection("Connected to your gaming PC"));
        }
        if("ringing".equals(call)){
            handler.removeCallbacks(expireCall);
            handler.postDelayed(expireCall,2200);
        }
    }
    private long generation;
    private void resetPrompt(){
        canAct=false;
        generation++;
    }
    void lock(boolean value){
        locked=value;
        if(locked){
            sync.reset();
            resetPrompt();
            if(connected)manager.notify(1,connection("Connected to your gaming PC"));
            if("ringing".equals(call))callAlert();
        }
    }
    @Override public IBinder onBind(Intent i){return null;}
    @Override public void onCreate(){
        super.onCreate();
        manager=getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(CHANNEL,"PC connection",NotificationManager.IMPORTANCE_LOW));
        manager.createNotificationChannel(new NotificationChannel("phone","In-game phone activity",NotificationManager.IMPORTANCE_DEFAULT));
        manager.createNotificationChannel(new NotificationChannel("whatup","WhatUp messages",NotificationManager.IMPORTANCE_DEFAULT));
        NotificationChannel calls=new NotificationChannel("calls","In-game calls",NotificationManager.IMPORTANCE_HIGH);
        calls.setSound(RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE),
            new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_NOTIFICATION_RINGTONE).build());
        manager.createNotificationChannel(calls);
        manager.createNotificationChannel(new NotificationChannel("route","Waypoints",NotificationManager.IMPORTANCE_DEFAULT));
        manager.createNotificationChannel(new NotificationChannel("test","Test notification",NotificationManager.IMPORTANCE_DEFAULT));
    }
    private Notification.Builder note(String group,String title,String body){
        PendingIntent tap=PendingIntent.getActivity(this,0,new Intent(this,Home.class),PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this,group).setSmallIcon(R.drawable.status).setContentTitle(title)
            .setContentText(body).setContentIntent(tap).setVisibility(Notification.VISIBILITY_PRIVATE);
    }
    private Notification.Action button(int code,String op,String title){
        Intent i=new Intent(this,Link.class).setAction(op).putExtra("generation",generation);
        PendingIntent p=PendingIntent.getService(this,code,i,PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Action.Builder action=new Notification.Action.Builder(null,title,p);
        if(Build.VERSION.SDK_INT>=31)action.setAuthenticationRequired(true);
        return action.build();
    }
    private Notification connection(String text){
        Notification.Builder n=note(CHANNEL,"Vice Phone",text).setOngoing(true).setOnlyAlertOnce(true);
        if(canAct&&!locked){
            if(call.isEmpty())n.addAction(button(21,"manual","Answer call"));
            n.addAction(button(22,"acceptAlert","Accept alert"));
        }
        return n.addAction(button(1,STOP,"Disconnect")).build();
    }
    private void prompt(boolean allowed){
        boolean changed=canAct!=allowed;
        canAct=allowed;
        if(changed){
            manager.notify(1,connection("Connected to your gaming PC"));
            if("ringing".equals(call))callAlert();
        }
    }
    @Override public int onStartCommand(Intent intent,int flags,int id){
        if(intent==null||STOP.equals(intent.getAction())){finish("Disconnected");return START_NOT_STICKY;}
        String op=intent.getAction();
        if("manual".equals(op)||"answerRinging".equals(op)||"acceptAlert".equals(op)){
            if(active!=this){stopSelf();return START_NOT_STICKY;}
            if(intent.getLongExtra("generation",-1)==generation&&connected&&canAct&&!locked&&
                SystemClock.elapsedRealtime()-received<1100&&
                !getSystemService(KeyguardManager.class).isDeviceLocked()){
                if("acceptAlert".equals(op))manual("accept");
                else if("answerRinging".equals(op)?"ringing".equals(call):call.isEmpty())manual("answer");
            }
            return START_NOT_STICKY;
        }
        String next=validate(intent.getStringExtra("url"));
        if(active==this)return START_NOT_STICKY;
        if(next!=null){
            address=android.net.Uri.parse(next).getAuthority();
            token=next.substring(next.indexOf('#')+1);
        }else if(intent.getBooleanExtra("resume",false)){
            address=Trust.saved(this);token=null;
        }
        if(!validAddress(address)){finish("Check your pairing link.");return START_NOT_STICKY;}
        startForeground(1,connection(token==null?"Looking for your PC":"Pairing with your PC"));
        resetPrompt();active=this;lastError="";baseline=false;phone=null;connected=false;snapshot=null;
        lostAt=SystemClock.elapsedRealtime();connect();handler.postDelayed(heartbeat,3000);
        return START_NOT_STICKY;
    }
    private final Runnable reconnect=this::connect;
    private void connect(){
        if(active!=this||socket!=null)return;
        handler.removeCallbacks(reconnect);
        started=SystemClock.elapsedRealtime();
        authenticated=false;
        whatUp.reset();inbox.reset();
        try{trust=new Trust(token);}catch(Exception e){finish("Pair again to replace the saved key.");return;}
        Request req=new Request.Builder().url("ws://"+address+"/link").header("Origin","http://"+address).build();
        final String hello=trust.hello();
        socket=client.newWebSocket(req,new WebSocketListener(){
            @Override public void onOpen(WebSocket ws,Response r){ws.send(hello);}
            @Override public void onMessage(WebSocket ws,String data){
                handler.post(()->{
                    if(ws!=socket||active!=Link.this)return;
                    if(authenticated||data.length()>512){ws.cancel();return;}
                    try{
                        JSONObject d=new JSONObject(data);
                        if(d.has("busy")){lost(ws);return;}
                        if(d.has("pair")){
                            if(token!=null)finish("Pairing expired. Press Alt + Home for a new code.");
                            else lost(ws);
                            return;
                        }
                        ws.send(trust.challenge(d));
                    }catch(Exception e){
                        if(token==null)lost(ws);else finish("Could not verify this PC. Scan the current code.");
                    }
                });
            }
            @Override public void onMessage(WebSocket ws,okio.ByteString data){
                final long arrivedAt=SystemClock.elapsedRealtime();
                handler.post(()->{
                    if(ws!=socket||active!=Link.this)return;
                    if(data.size()>(authenticated?4000016:4096)){lost(ws);return;}
                    try{
                        byte[] plain=trust.decryptBytes(data);
                        if(authenticated&&plain.length>=12&&plain[0]=='V'&&plain[1]=='P'){
                            if(lens!=null)lens.packet(plain);
                            return;
                        }
                        if(plain.length>4096){lost(ws);return;}
                        String clear=new String(plain,java.nio.charset.StandardCharsets.UTF_8);
                        if(!authenticated){
                            if(!new JSONObject(clear).optBoolean("saved")){
                                finish("PC could not save the pairing. Check the VicePhone folder.");return;
                            }
                            trust.save(Link.this,address);
                            token=null;authenticated=true;retry=1;
                            stopDiscovery();
                        }else receive(clear,arrivedAt);
                    }catch(Exception e){
                        if(token!=null)finish("Could not save this pairing. Scan a new code.");else lost(ws);
                    }
                });
            }
            @Override public void onClosing(WebSocket ws,int c,String why){ws.close(1000,null);lost(ws);}
            @Override public void onClosed(WebSocket ws,int c,String why){lost(ws);}
            @Override public void onFailure(WebSocket ws,Throwable e,Response r){lost(ws);}
        });
    }
    private void stopDiscovery(){
        if(discovery!=null){discovery.close();discovery=null;}
    }
    private void discover(){
        if(discovery!=null||token!=null)return;
        discovery=new Discovery(getApplicationContext(),addr->handler.post(()->{
            if(active!=this||connected||authenticated||discovery==null||token!=null)return;
            if(addr.equals(address)&&socket!=null)return;
            if(socket!=null){socket.cancel();socket=null;}
            address=addr;connect();
        }));
    }
    private void transmit(String data){
        if(!authenticated||socket==null)return;
        try{if(!socket.send(trust.encrypt(data)))lost(socket);}
        catch(Exception e){lost(socket);}
    }
    private long received;
    private final Runnable heartbeat=new Runnable(){
        public void run(){
            if(active!=Link.this)return;
            long now=SystemClock.elapsedRealtime();
            if(socket!=null){
                if(now-(connected?received:started)>10000)lost(socket);
                else if(authenticated)transmit("ping");
            }
            if(!connected&&token!=null&&now-lostAt>30000){finish("Could not reach the PC. Check Wi-Fi and scan again.");return;}
            if(!connected&&now-lostAt>1800)discover();
            handler.postDelayed(this,3000);
        }
    };
    void lost(WebSocket ws){
        handler.post(()->{
            if(ws!=socket||active!=this)return;
            clearCall();
            resetPrompt();
            if(connected){lostAt=SystemClock.elapsedRealtime();manager.notify(1,connection("Waiting for your game"));}
            inbox.reset();clearMessageAlert();
            if(lens!=null)lens.close();cameraState=-1;
            connected=false;authenticated=false;snapshot=null;reply=null;baseline=false;phone=null;socket=null;
            sync.reset();autoReply=false;autoAck=-1;manualReplies=0;
            ws.cancel();discover();
            handler.postDelayed(reconnect,retry*1000L);
            retry=Math.min(10,retry*2);
        });
    }
    private void manual(String action){
        sync.manual(action,SystemClock.elapsedRealtime());
        manualReplies++;
        transmit(action);
    }
    void send(String action){
        handler.post(()->{
            if(!locked&&connected&&action.matches("open|up|down|left|right|back|select|accept|decline|respond|photo|reminders|answer|tabLeft|tabRight|extra|options|gridSelect|(up|down|select|back):[0-9a-f]{8}"))manual(action);
        });
    }
    void alert(String group,int id,String body){
        if(!manager.areNotificationsEnabled())return;
        manager.notify(id,note(group,"Vice Phone",body).setAutoCancel(true).setTimeoutAfter(90000).build());
    }
    void testAlert(){handler.post(()->alert("test",8,"Test notification from Vice Phone"));}
    void receive(String data,long arrivedAt){
        try {
            JSONObject d=new JSONObject(data);
            if(d.has("pair")){finish("Pairing expired. Scan a new code.");return;}
            if(d.has("busy")){socket.cancel();lost(socket);return;}
            // Auto inputs are sent only with an empty reply queue. Consume their
            // receipts here so a new WebView shortcut cannot claim a stale ack.
            if(d.has("request")){
                if(autoReply){
                    autoReply=false;
                    autoAck=d.optLong("request",-1);
                    if(autoAck<0)sync.reset();
                }else{
                    if(manualReplies>0)manualReplies--;
                    // A later accepted input may replace the previous ack between samples.
                    if(!d.isNull("request"))autoAck=-1;
                    reply=data;
                }
                return;
            }
            if(d.has("whatUpBook")){
                if(connected&&authenticated&&inbox.offered){
                    String previous=inbox.owner;
                    inbox.packet(d);
                    if(!previous.isEmpty()&&!previous.equals(inbox.owner))clearMessageAlert();
                }
                return;
            }
            if(d.has("whatUpEvent")){
                if(!connected||!authenticated)return;
                JSONArray a=d.optJSONArray("lines");
                if(a==null||a.length()<1||a.length()>4)return;
                String[] lines=new String[a.length()];
                for(int i=0;i<lines.length;i++)lines[i]=a.optString(i,"");
                String body=whatUp.batch(d.optLong("whatUpEvent"),lines);
                if(body!=null&&manager.areNotificationsEnabled()){
                    try{
                        JSONArray names=d.optJSONArray("names"),keys=d.optJSONArray("threads");
                        String sender=names==null?"":names.optString(0,"");
                        String thread=keys==null?"":keys.optString(0,"");
                        boolean group=false;
                        for(int i=1;i<lines.length;i++){
                            if(keys==null||!thread.equals(keys.optString(i,"")))thread="";
                            if(names==null||!sender.equals(names.optString(i,"")))group=true;
                        }
                        if(group){
                            StringBuilder combined=new StringBuilder();
                            for(int i=0;i<lines.length;i++){
                                if(i>0)combined.append('\n');
                                combined.append(names.optString(i,"WhatUp")).append(": ").append(lines[i]);
                            }
                            body=combined.toString();
                        }
                        String title=!group&&!sender.isEmpty()?sender+" · WhatUp":"WhatUp · GTA VI";
                        notificationTap=java.util.UUID.randomUUID().toString();
                        Intent go=new Intent(this,Home.class).setAction(Home.READ_WHATUP)
                            .putExtra("messageTap",notificationTap)
                            .putExtra("thread",thread).putExtra("owner",d.optString("owner",""))
                            .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP|Intent.FLAG_ACTIVITY_SINGLE_TOP);
                        PendingIntent tap=PendingIntent.getActivity(this,12,go,
                            PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
                        Notification.Builder n=note("whatup",title,body).setContentIntent(tap)
                            .setCategory(Notification.CATEGORY_MESSAGE)
                            .setStyle(new Notification.BigTextStyle().bigText(body))
                            .setPublicVersion(note("whatup","Vice Phone","WhatUp activity").build())
                            .setAutoCancel(true).setTimeoutAfter(180000);
                        manager.notify(12,n.build());
                    }catch(SecurityException ignored){}
                }
                return;
            }
            if(!d.has("live"))return;
            cameraState=d.optInt("lens",-1);
            previewAvailable=d.optBoolean("canView");
            viewState=d.optString("viewState","");
            if(authenticated&&d.optBoolean("whatUpTest")&&d.optBoolean("live")){
                NotificationChannel c=manager.getNotificationChannel("whatup");
                inbox.offered=d.optBoolean("whatUpReader");
                boolean alerts=manager.areNotificationsEnabled() && c!=null &&
                    c.getImportance()!=NotificationManager.IMPORTANCE_NONE;
                if(whatUp.request(true,inbox.offered||alerts))transmit(inbox.offered?"whatup-v2":"whatup-v1");
            }
            received=arrivedAt;
            if(!connected){manager.notify(1,connection("Connected to your gaming PC"));connected=true;}
            snapshot=data;
            if(!d.getBoolean("live")){
                // The bridge can connect before the first game tick. Retain the
                // short foreground trigger only during that initial handshake.
                if(baseline){sync.reset();inbox.clear();clearMessageAlert();}
                clearCall();prompt(false);baseline=false;phone=null;
                return;
            }
            updateCall(d.isNull("call")?"":d.optString("call"));
            prompt(!locked&&d.optBoolean("controls")&&d.optBoolean("focus")&&d.optJSONArray("pos")!=null);
            if(!d.isNull("phone")){
                boolean shown=d.getBoolean("phone");
                if(call.isEmpty()&&Boolean.FALSE.equals(phone)&&shown&&!sync.expectingOpen(received)&&received-lastAlert>5000){
                    lastAlert=received;alert("phone",2,"In-game phone opened");
                }
                phone=shown;
            }else phone=null;
            if(autoAck>=0&&d.optLong("ack",-1)==autoAck&&d.optInt("result")!=0){
                autoAck=-1;
                if(d.optInt("result")!=1)sync.reset();
            }
            String nextAction=sync.sample(received,lens==null&&canAct&&(call.isEmpty()||"idle".equals(call)),
                phone,d.isNull("grid")?null:d.getBoolean("grid"),d.optBoolean("gridReady"),
                autoReply||autoAck>=0||manualReplies>0||SystemClock.elapsedRealtime()-received>500);
            if(nextAction!=null){
                autoReply=true;
                transmit(nextAction);
            }
            if(Boolean.FALSE.equals(phone)&&sync.expectingOpen(received)){
                d.put("opening",true);
                snapshot=d.toString();
            }
            JSONArray wp=d.optJSONArray("waypoint"),pos=d.optJSONArray("pos");
            String next=wp==null?"":Math.round(wp.getDouble(0))+","+Math.round(wp.getDouble(1));
            if(!next.equals(waypoint)){
                if(baseline&&!next.isEmpty())alert("route",3,"New waypoint set in game");
                waypoint=next;arrived=false;
            }
            if(pos!=null&&wp!=null){
                double remaining=Math.hypot(wp.getDouble(0)-pos.getDouble(0),wp.getDouble(1)-pos.getDouble(1));
                if(remaining<35&&!arrived){
                    if(baseline)alert("route",4,"Within 35 m of your waypoint");
                    arrived=true;
                }
            }
            baseline=true;
        } catch(JSONException e){finish("Invalid game data");}
    }
    void finish(String reason){lastError=reason;stopSelf();}
    @Override public void onDestroy(){
        active=null;handler.removeCallbacksAndMessages(null);
        if(socket!=null)socket.close(1000,null);
        stopDiscovery();socket=null;snapshot=null;reply=null;address=null;token=null;trust=null;
        client.dispatcher().cancelAll();client.connectionPool().evictAll();
        stopForeground(STOP_FOREGROUND_REMOVE);manager.cancelAll();super.onDestroy();
    }
}
