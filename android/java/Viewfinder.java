package local.vicephone.companion;

import android.content.*;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.hardware.*;
import android.net.Uri;
import android.os.*;
import android.provider.MediaStore;
import android.view.*;
import android.widget.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicBoolean;
import java.nio.ByteBuffer;
import java.io.*;
import org.json.JSONObject;
import static android.view.ViewGroup.LayoutParams.*;
import static android.view.Gravity.*;

// An active, foreground-only camera remote. No physical camera or microphone.
final class Viewfinder extends LinearLayout implements SensorEventListener{
    final Link link;
    private final SensorManager sensors;
    private final Sensor gyro;
    private final TextView status,motion,mode,preview,shoot,hint;
    private final LinearLayout travel,options;
    private final TextView aim,saveButton;
    private boolean aiming;
    private final ImageView picture;
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final AtomicBoolean decoding=new AtomicBoolean();
    private boolean closed,free,tracking,touching,scaling,pending;
    private float gx,gy,dx,dy,zoom,forward,right,lift;
    private long gyroAt,zoomAt,lastShot,requestedAt,lastFrame,noticeUntil;
    private int token,shot,liveMode;
    private float startX,startY;
    private String note="";
    private static final int PAPER=0xffeef7ff, BLUE=0xff79e6d3, PANEL=0xff203047;
    private int dp(int d){return Math.round(getResources().getDisplayMetrics().density*d);}
    private LayoutParams cell(int w,int h,float weight){return new LayoutParams(w,h,weight);}
    private LinearLayout strip(){
        LinearLayout row=new LinearLayout(getContext());row.setGravity(CENTER);
        addView(row,cell(MATCH_PARENT,dp(54),0));return row;
    }
    private TextView label(String name,int size,int color){
        TextView t=new TextView(getContext());t.setText(name);t.setTextColor(color);t.setGravity(CENTER);
        t.setTextSize(size);t.setIncludeFontPadding(false);return t;
    }
    private void style(TextView v,boolean selected){
        GradientDrawable bg=new GradientDrawable();bg.setCornerRadius(dp(22));
        bg.setColor(selected?BLUE:PANEL);v.setBackground(bg);
        v.setTextColor(selected?0xff0c2731:PAPER);
    }
    private TextView button(LinearLayout row,String name,Runnable tap){
        TextView t=label(name,14,PAPER);style(t,false);t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setOnClickListener(v->tap.run());t.setFocusable(true);
        LayoutParams p=cell(0,dp(46),1);p.setMargins(dp(3),0,dp(3),0);row.addView(t,p);return t;
    }
    private void hold(LinearLayout row,String name,java.util.function.Consumer<Float> change){
        TextView v=button(row,name,()->{});
        v.setOnTouchListener((view,e)->{
            boolean down=e.getActionMasked()==MotionEvent.ACTION_DOWN||e.getActionMasked()==MotionEvent.ACTION_MOVE;
            style(v,down);change.accept(down?1f:0f);return true;
        });
    }
    Viewfinder(Context ctx,Link owner,Runnable exit){
        super(ctx);link=owner;setOrientation(VERTICAL);setClickable(true);setBackgroundColor(0xff091421);
        setPadding(dp(7),dp(3),dp(7),dp(6));setKeepScreenOn(true);
        sensors=(SensorManager)ctx.getSystemService(Context.SENSOR_SERVICE);
        gyro=sensors.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
        LinearLayout top=strip();
        button(top,"Back",exit);
        mode=button(top,"Freecam",this::toggleMode);
        preview=button(top,"Preview",this::togglePreview);
        status=label("Camera",14,BLUE);status.setPadding(0,dp(6),0,dp(6));addView(status,cell(MATCH_PARENT,WRAP_CONTENT,0));
        FrameLayout pad=new FrameLayout(ctx);pad.setBackgroundColor(Color.BLACK);
        picture=new ImageView(ctx);picture.setScaleType(ImageView.ScaleType.FIT_CENTER);
        pad.addView(picture,new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));
        pad.addView(new View(ctx){
            final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas c){
                float x=getWidth()/2f,y=getHeight()/2f;
                pen.setColor(0x80ffffff);pen.setStrokeWidth(dp(1));
                c.drawLine(x-dp(13),y,x+dp(13),y,pen);c.drawLine(x,y-dp(13),x,y+dp(13),pen);
            }
        },new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));
        hint=label("Drag to aim  ·  Pinch to zoom",14,PAPER);hint.setBackgroundColor(0x990c1928);
        pad.addView(hint,new FrameLayout.LayoutParams(MATCH_PARENT,dp(35),BOTTOM));
        addView(pad,cell(MATCH_PARENT,0,1));
        ScaleGestureDetector pinch=new ScaleGestureDetector(ctx,new ScaleGestureDetector.SimpleOnScaleGestureListener(){
            @Override public boolean onScale(ScaleGestureDetector d){
                zoom=clamp((d.getScaleFactor()-1)*14);zoomAt=now();return true;
            }
        });
        pad.setContentDescription("Drag to aim or pinch to zoom");
        pad.setOnTouchListener((v,e)->{
            pinch.onTouchEvent(e);
            int action=e.getActionMasked();
            if(action==MotionEvent.ACTION_DOWN){
                touching=true;startX=e.getX();startY=e.getY();dx=dy=0;scaling=false;
            }
            if(e.getPointerCount()>1){scaling=true;dx=dy=0;}
            if(action==MotionEvent.ACTION_MOVE&&!scaling){
                dx=clamp((e.getX()-startX)/dp(90));dy=clamp((e.getY()-startY)/dp(90));
            }
            if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL){
                touching=false;dx=dy=zoom=0;
            }
            return true;
        });
        options=strip();
        button(options,"Game back",this::gameBack);
        aim=button(options,"Aim",this::toggleAim);
        button(options,"OK",()->{
            if(link.gamePhoneOpen())link.send("select");
            else notice("Use OK on an in-game prompt");
        });
        travel=strip();travel.setVisibility(GONE);
        hold(travel,"←",v->right=-v);hold(travel,"↑",v->forward=v);hold(travel,"↓",v->forward=-v);
        hold(travel,"→",v->right=v);hold(travel,"Up",v->lift=v);hold(travel,"Down",v->lift=-v);
        LinearLayout controls=strip();
        motion=button(controls,"Gyro",this::motion);
        shoot=button(controls,"Shutter",this::fire);style(shoot,true);
        saveButton=button(controls,"Save",this::save);
        link.lens=this;post(tick);
    }
    private static long now(){return SystemClock.elapsedRealtime();}
    private static float clamp(float value){return Math.max(-1,Math.min(1,value));}
    private static int axis(float value){return Math.round(1000*clamp(value));}
    private void notice(String text){note=text;noticeUntil=now()+2350;}
    private void gameBack(){
        if(link.gamePhoneOpen()){link.send("back");aiming=false;style(aim,false);}
        else notice("The game phone is closed");
    }
    private void toggleAim(){aiming=!aiming;style(aim,aiming);}
    private void toggleMode(){
        if(!free&&link.gamePhoneOpen()){notice("Use Game back until the phone closes");return;}
        free=!free;mode.setText(free?"Game":"Freecam");style(mode,free);
        aiming=false;style(aim,false);
        options.setVisibility(free?GONE:VISIBLE);saveButton.setVisibility(free?GONE:VISIBLE);
        travel.setVisibility(free?VISIBLE:GONE);shoot.setText(free?"Save photo":"Shutter");
        forward=right=lift=dx=dy=zoom=0;noticeUntil=0;
    }
    private void stopPreview(){
        token=0;lastFrame=0;pending=false;picture.setImageDrawable(null);
        style(preview,false);preview.setText("Preview");
        hint.setText("Drag to aim  ·  Pinch to zoom");
    }
    private void togglePreview(){
        if(token!=0){stopPreview();return;}
        if(!link.previewReady()){notice("Preview helper unavailable on PC");return;}
        token=ThreadLocalRandom.current().nextInt(1,Integer.MAX_VALUE);
        shot=0;requestedAt=now();style(preview,true);preview.setText("Stop");
        hint.setText("Select the game window on your PC");
    }
    private void motion(){
        if(tracking){sensors.unregisterListener(this);tracking=false;}
        else if(gyro!=null)tracking=sensors.registerListener(this,gyro,SensorManager.SENSOR_DELAY_GAME);
        if(gyro==null)notice("No gyroscope available. Drag to aim.");
        style(motion,tracking);gx=gy=0;
    }
    @Override public void onAccuracyChanged(Sensor sensor,int accuracy){}
    @Override public void onSensorChanged(SensorEvent event){
        if(!tracking||closed)return;
        float x=event.values[0],y=event.values[1];
        switch(getDisplay().getRotation()){
            case Surface.ROTATION_90:{float t=x;x=y;y=-t;break;}
            case Surface.ROTATION_180:x=-x;y=-y;break;
            case Surface.ROTATION_270:{float t=x;x=-y;y=t;break;}
        }
        gx=.68f*gx-.32f*y*.70f;gy=.68f*gy-.32f*x*.70f;gyroAt=now();
    }
    private void fire(){
        if(free){save();return;}
        if(liveMode!=1){notice("Open Camera in game and focus the game");return;}
        if(now()-lastShot<500)return;
        lastShot=now();link.send("photo");
        notice("Shutter sent · Check the game for Save");
    }
    private void save(){
        if(pending)return;
        if(lastFrame==0||now()-lastFrame>2000){notice("Start Preview to save to Android");return;}
        if(Build.VERSION.SDK_INT<29){notice("Saving needs Android 10 or later");return;}
        pending=true;shot++;lastShot=now();notice("Saving to Pictures…");
    }
    private final Runnable tick=new Runnable(){
        public void run(){
            if(closed)return;
            long time=now();
            if(!link.lensReady()){close();return;}
            if(time-gyroAt>100)gx=gy=0;
            if(time-zoomAt>140)zoom=0;
            if(pending&&time-lastShot>5500){pending=false;notice("Save timed out");}
            if(token!=0){
                String state=link.viewState;
                if(time-requestedAt>1000&&("cancelled".equals(state)||"failed".equals(state)||"ended".equals(state))){
                    stopPreview();notice("Preview ended on PC");
                }else if(lastFrame!=0&&time-lastFrame>3000)hint.setText("Waiting for game window…");
                else if(lastFrame==0&&time-requestedAt>75000){stopPreview();notice("Preview timed out");}
            }
            liveMode=link.cameraState;
            String line=free?(liveMode==2?"Freecam · Hold arrows to travel":"Freecam unavailable · Close the game phone"):
                liveMode==1?"Game camera · Shutter uses game controls":
                liveMode==4?"Select Camera on the in-game phone":"Waiting for game focus";
            status.setText(time<noticeUntil?note:line);
            float x=touching?dx:gx,y=touching?dy:gy;
            if(Math.abs(x)<.018)x=0;if(Math.abs(y)<.018)y=0;
            link.pose("cam:"+(free?2:aiming?3:1)+","+axis(x)+","+axis(y)+","+axis(zoom)+","+axis(forward)+","+axis(right)+","+axis(lift)+","+token+","+shot);
            postDelayed(this,40);
        }
    };
    void packet(byte[] data){
        if(closed||token==0||data.length<16)return;
        ByteBuffer b=ByteBuffer.wrap(data);
        int type=b.getInt(),id=b.getInt(),seq=b.getInt();
        if(id!=token||data[12]!=(byte)0xff||data[13]!=(byte)0xd8)return;
        if(type==0x56505331&&seq==shot&&pending){
            pending=false;
            final Context context=getContext().getApplicationContext();
            worker.execute(()->{
                boolean ok=writePhoto(context,data);
                post(()->notice(ok?"Saved to Pictures / Vice Phone":"Could not save photo"));
            });
        }else if(type==0x56504631&&data.length<=350000&&decoding.compareAndSet(false,true)){
            worker.execute(()->{
                BitmapFactory.Options opts=new BitmapFactory.Options();opts.inJustDecodeBounds=true;
                BitmapFactory.decodeByteArray(data,12,data.length-12,opts);
                Bitmap image=opts.outWidth>0&&opts.outWidth<=1088&&opts.outHeight>0&&opts.outHeight<=720?
                    BitmapFactory.decodeByteArray(data,12,data.length-12):null;
                post(()->{decoding.set(false);if(id==token&&!closed&&image!=null){
                    picture.setImageBitmap(image);lastFrame=now();hint.setText("Live  ·  Save copies this window to Pictures");
                }});
            });
        }
    }
    private static boolean writePhoto(Context ctx,byte[] jpg){
        if(Build.VERSION.SDK_INT<29)return false;
        ContentResolver resolver=ctx.getContentResolver();Uri uri=null;
        try{
            ContentValues v=new ContentValues();
            v.put(MediaStore.Images.Media.DISPLAY_NAME,"VicePhone-"+System.currentTimeMillis()+".jpg");
            v.put(MediaStore.Images.Media.MIME_TYPE,"image/jpeg");
            v.put(MediaStore.Images.Media.RELATIVE_PATH,"Pictures/Vice Phone");
            v.put(MediaStore.Images.Media.IS_PENDING,1);
            uri=resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI,v);
            if(uri==null)return false;
            try(OutputStream s=resolver.openOutputStream(uri)){s.write(jpg,12,jpg.length-12);}
            v.clear();v.put(MediaStore.Images.Media.IS_PENDING,0);
            if(resolver.update(uri,v,null,null)!=1)throw new IOException();
            return true;
        }catch(Exception e){
            if(uri!=null)try{resolver.delete(uri,null,null);}catch(Exception ignored){}
            return false;
        }
    }
    void close(){
        if(closed)return;
        closed=true;removeCallbacks(tick);sensors.unregisterListener(this);
        if(link.lens==this){link.pose("cam:0,0,0,0,0,0,0,0,0");link.lens=null;}
        worker.shutdown();stopPreview();setKeepScreenOn(false);
        if(getParent() instanceof ViewGroup){
            ViewGroup root=(ViewGroup)getParent();
            root.removeView(this);
            if(root.getChildCount()>0)root.getChildAt(0).setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_AUTO);
        }
    }
}
