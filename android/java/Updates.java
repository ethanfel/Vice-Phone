package local.vicephone.companion;

import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.net.Uri;
import android.os.*;
import android.provider.Settings;
import android.view.View;
import android.widget.*;
import java.io.*;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import okhttp3.*;
import org.json.*;

// No game connection, credentials or WebView network access are needed.
final class Updates {
    private static final String REPO="ethanfel/Vice-Phone";
    private static final String API="https://api.github.com/repos/"+REPO+"/releases?per_page=100";
    private static final String VERSION="(?:0|[1-9][0-9]{0,6})(?:\\.(?:0|[1-9][0-9]{0,6})){2}(?:-[a-zA-Z0-9-]+(?:\\.[a-zA-Z0-9-]+)*)?";
    private static final OkHttpClient HTTP=new OkHttpClient.Builder().callTimeout(50,TimeUnit.SECONDS)
        .connectTimeout(10,TimeUnit.SECONDS).followSslRedirects(false).build();
    private static final AtomicBoolean busy=new AtomicBoolean();
    private final Activity home;
    private final SharedPreferences prefs;
    private final PackageInfo installed;
    private final File apk;
    private TextView status;
    private Button install,check;
    private RadioGroup channels;
    private String ready="",note="";
    private boolean foreground;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private static final long INTERVAL=6*60*60*1000L;
    private final Runnable timer=this::resume;

    Updates(Activity home){
        this.home=home;
        prefs=home.getSharedPreferences("github-updates",0);
        apk=new File(home.getCacheDir(),"vice-update.apk");
        try{ installed=home.getPackageManager().getPackageInfo(home.getPackageName(),PackageManager.GET_SIGNATURES); }
        catch(PackageManager.NameNotFoundException e){throw new IllegalStateException(e);}
        if(!installed.versionName.equals(prefs.getString("installed",""))){
            prefs.edit().putString("installed",installed.versionName).remove("checked").remove("version").remove("note").apply();
            apk.delete();
        }
    }
    private String channel(){return prefs.getString("channel","release");}
    void pause(){foreground=false;ui.removeCallbacks(timer);}
    void resume(){
        foreground=true;
        ui.removeCallbacks(timer);
        ui.postDelayed(timer,300000);
        long age=System.currentTimeMillis()-prefs.getLong("checked",0);
        if(!"off".equals(channel())&&(age<0||age>=INTERVAL))start();
        else if(ready.isEmpty()&&!busy.get()&&apk.isFile()&&prefs.getString("version","").length()>0)restore();
    }
    private void restore(){
        if(!busy.compareAndSet(false,true))return;
        new Thread(()->{
            String name=prefs.getString("version","");
            boolean ok=valid(apk,name);
            ui.post(()->{
                busy.set(false);
                if(ok)ready=name;
                else prefs.edit().remove("version").apply();
                render();
            });
        },"Vice cached update").start();
    }
    private Button action(LinearLayout layout,String title,Runnable run){
        Button b=new Button(home);b.setText(title);b.setAllCaps(false);
        b.setOnClickListener(v->run.run());layout.addView(b,-1,-2);return b;
    }
    void show(){
        if(!foreground||home.isFinishing())return;
        LinearLayout l=new LinearLayout(home);l.setOrientation(LinearLayout.VERTICAL);
        int px=(int)(20*home.getResources().getDisplayMetrics().density);l.setPadding(px,0,px,px);
        TextView info=new TextView(home);info.setText("Vice Phone "+installed.versionName+"\nRelease follows stable builds. Dev also includes prereleases.");
        l.addView(info);
        channels=new RadioGroup(home);
        channels.setOrientation(LinearLayout.HORIZONTAL);
        for(String name:new String[]{"Release","Dev","Off"}){
            RadioButton b=new RadioButton(home);b.setId(View.generateViewId());
            b.setTag(name.toLowerCase(java.util.Locale.ROOT));b.setText(name);
            channels.addView(b);if(channel().equals(b.getTag()))channels.check(b.getId());
        }
        l.addView(channels);
        status=new TextView(home);status.setPadding(0,px,0,px);l.addView(status);
        check=action(l,"Check now",this::start);
        install=action(l,"Install update",this::install);
        channels.setOnCheckedChangeListener((group,id)->{
            if(id==-1||busy.get())return;
            String selected=(String)group.findViewById(id).getTag();
            prefs.edit().putString("channel",selected).remove("checked").remove("version").remove("note").apply();
            ready=note="";apk.delete();
            if(!selected.equals("off"))start();else render();
        });
        render();
        ScrollView scroll=new ScrollView(home);scroll.addView(l);
        new AlertDialog.Builder(home).setTitle("GitHub updates").setView(scroll).setNegativeButton("Done",null)
            .setOnDismissListener(d->{status=null;install=null;check=null;channels=null;}).show();
    }
    private void render(){
        if(status==null)return;
        boolean off="off".equals(channel());
        status.setText(off?"Automatic checks off.":busy.get()?"Checking GitHub…":
            !ready.isEmpty()?"Verified update ready · "+ready:
            !note.isEmpty()?note:prefs.getString("note","Checks run every six hours while the app is open."));
        for(int i=0;i<channels.getChildCount();i++)channels.getChildAt(i).setEnabled(!busy.get());
        check.setEnabled(!off&&!busy.get());
        install.setVisibility(ready.isEmpty()||off?View.GONE:View.VISIBLE);
        install.setEnabled(!busy.get());
    }
    static int compare(String a,String b){
        String[] x=a.split("-",2),y=b.split("-",2);
        String[] m=x[0].split("\\."),n=y[0].split("\\.");
        for(int i=0;i<3;i++){int c=Integer.compare(Integer.parseInt(m[i]),Integer.parseInt(n[i]));if(c!=0)return c;}
        if(x.length!=y.length)return y.length-x.length;
        if(x.length==1)return 0;
        m=x[1].split("\\.");n=y[1].split("\\.");
        for(int i=0;i<Math.min(m.length,n.length);i++){
            boolean p=m[i].matches("[0-9]+"),q=n[i].matches("[0-9]+");
            int c=p!=q?(p?-1:1):p?new java.math.BigInteger(m[i]).compareTo(new java.math.BigInteger(n[i])):m[i].compareTo(n[i]);
            if(c!=0)return c;
        }
        return m.length-n.length;
    }
    static class Asset{
        String name,url,hash;long size;
    }
    static Asset select(JSONArray releases,String current,boolean dev){
        Asset best=null;
        for(int i=0;i<releases.length();i++){
            JSONObject row=releases.optJSONObject(i);
            if(row==null||row.optBoolean("draft",true))continue;
            String tag=row.optString("tag_name");
            if(tag.length()>80||!tag.startsWith("v"))continue;
            String version=tag.substring(1);
            if(!version.matches(VERSION)||(!dev&&(version.contains("-")||row.optBoolean("prerelease",true))))continue;
            if(compare(version,best==null?current:best.name)<=0)continue;
            JSONArray files=row.optJSONArray("assets");if(files==null)continue;
            String name="VicePhone-"+version+".apk";
            String url="https://github.com/"+REPO+"/releases/download/"+tag+"/"+name;
            for(int j=0;j<files.length();j++){
                JSONObject f=files.optJSONObject(j);
                if(f==null||!name.equals(f.optString("name"))||!"uploaded".equals(f.optString("state"))
                    ||!url.equals(f.optString("browser_download_url")))continue;
                long size=f.optLong("size",0);String hash=f.optString("digest");
                if(size<=0||size>67108864||!hash.matches("sha256:[a-f0-9]{64}"))continue;
                best=new Asset();best.name=version;best.url=url;best.size=size;best.hash=hash.substring(7);
            }
        }
        return best;
    }
    private static String fetch(String url,long limit,OutputStream out)throws Exception{
        Request r=new Request.Builder().url(url).header("User-Agent","VicePhone-Android").build();
        MessageDigest sha=MessageDigest.getInstance("SHA-256");
        try(Response response=HTTP.newCall(r).execute()){
            if(!response.isSuccessful()||response.body()==null)throw new IOException();
            InputStream in=response.body().byteStream();
            byte[] buf=new byte[32768];long count=0;int len;
            while((len=in.read(buf))!=-1){
                count+=len;if(count>limit)throw new IOException();
                out.write(buf,0,len);sha.update(buf,0,len);
            }
        }
        StringBuilder text=new StringBuilder();for(byte b:sha.digest())text.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
        return text.toString();
    }
    private boolean valid(File f,String version){
        try{
            PackageInfo p=home.getPackageManager().getPackageArchiveInfo(f.getPath(),PackageManager.GET_SIGNATURES);
            return p!=null&&installed.packageName.equals(p.packageName)&&version.equals(p.versionName)
                &&version.matches(VERSION)&&compare(version,installed.versionName)>0
                &&(Build.VERSION.SDK_INT>=28?p.getLongVersionCode()>installed.getLongVersionCode():p.versionCode>installed.versionCode)
                &&p.signatures!=null&&p.signatures.length==1&&Arrays.equals(p.signatures,installed.signatures);
        }catch(Exception e){return false;}
    }
    private void start(){
        if("off".equals(channel())||!busy.compareAndSet(false,true))return;
        render();
        new Thread(()->{
            File temp=new File(home.getCacheDir(),"vice-incoming.apk");
            String result="GitHub unavailable. Try again later.",found="";
            long next=System.currentTimeMillis()-INTERVAL+900000;
            try{
                ByteArrayOutputStream body=new ByteArrayOutputStream();
                fetch(API,5000000,body);
                Asset asset=select(new JSONArray(body.toString("UTF-8")),installed.versionName,channel().equals("dev"));
                if(asset==null){
                    result="No newer compatible Android build.";
                    prefs.edit().remove("version").apply();
                    apk.delete();
                }
                else{
                    if(!valid(apk,asset.name)){
                        String hash;
                        try(FileOutputStream file=new FileOutputStream(temp)){hash=fetch(asset.url,asset.size,file);}
                        if(temp.length()!=asset.size||!asset.hash.equals(hash)||!valid(temp,asset.name)){
                            result="Update verification failed. Keeping the installed app.";throw new IOException();
                        }
                        if(!temp.renameTo(apk))throw new IOException();
                    }
                    found=asset.name;result="Update ready.";
                }
                next=System.currentTimeMillis();
            }catch(Exception ignored){}finally{temp.delete();}
            final String v=found,t=result;
            prefs.edit().putLong("checked",next).putString("note",result).apply();
            ui.post(()->{
                busy.set(false);note=t;
                if(!apk.isFile())ready="";
                if(!v.isEmpty()){
                    ready=v;prefs.edit().putString("version",v).apply();
                    if(foreground&&!home.isFinishing()&&status==null&&!v.equals(prefs.getString("offered",""))){
                        prefs.edit().putString("offered",v).apply();
                        new AlertDialog.Builder(home).setTitle("Vice Phone "+v)
                          .setMessage("A verified update is ready. Android will ask you to confirm installation.")
                          .setPositiveButton("Install",(d,i)->install()).setNegativeButton("Later",null).show();
                    }
                }
                render();
            });
        },"Vice GitHub updates").start();
    }
    private void install(){
        if(!foreground||ready.isEmpty()||busy.get())return;
        if(!home.getPackageManager().canRequestPackageInstalls()){
            Toast.makeText(home,"Allow Vice Phone, then return and tap Install update again.",Toast.LENGTH_LONG).show();
            try{home.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,Uri.parse("package:"+home.getPackageName())));}
            catch(ActivityNotFoundException e){Toast.makeText(home,"Allow Vice Phone to install apps in Android settings.",Toast.LENGTH_LONG).show();}
            return;
        }
        if(!busy.compareAndSet(false,true))return;
        render();
        new Thread(()->{
            PackageInstaller pi=home.getPackageManager().getPackageInstaller();int id=-1;
            try{
                if(!valid(apk,ready))throw new IOException();
                PackageInstaller.SessionParams params=new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
                params.setAppPackageName(home.getPackageName());
                if(Build.VERSION.SDK_INT>=31)params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_REQUIRED);
                id=pi.createSession(params);
                try(PackageInstaller.Session session=pi.openSession(id)){
                    try(InputStream in=new FileInputStream(apk);OutputStream out=session.openWrite("base.apk",0,apk.length())){
                        byte[] bytes=new byte[32768];int n;while((n=in.read(bytes))>0)out.write(bytes,0,n);
                        session.fsync(out);
                    }
                    PendingIntent receiver=PendingIntent.getBroadcast(home,id,new Intent(home,Result.class),
                        PendingIntent.FLAG_UPDATE_CURRENT|(Build.VERSION.SDK_INT>=31?PendingIntent.FLAG_MUTABLE:0));
                    session.commit(receiver.getIntentSender());id=-1;
                }
            }catch(Exception e){
                if(id>=0)try{pi.abandonSession(id);}catch(Exception ignored){}
                ui.post(()->Toast.makeText(home,"Unable to start Android installer.",Toast.LENGTH_LONG).show());
            }finally{ui.post(()->{busy.set(false);render();});}
        },"Vice installer").start();
    }
    public static final class Result extends BroadcastReceiver{
        @Override public void onReceive(Context c,Intent i){
            int s=i.getIntExtra(PackageInstaller.EXTRA_STATUS,-1);
            if(s==PackageInstaller.STATUS_PENDING_USER_ACTION){
                Intent confirm=i.getParcelableExtra(Intent.EXTRA_INTENT);
                if(confirm!=null)c.startActivity(confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            }else if(s!=PackageInstaller.STATUS_SUCCESS)
                Toast.makeText(c,"Update not installed. Retry in Options.",Toast.LENGTH_LONG).show();
        }
    }
}
