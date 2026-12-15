package local.vicephone.companion;

import android.app.Activity;
import android.hardware.Camera;
import android.view.*;
import android.graphics.ImageFormat;
import android.os.*;
import java.util.function.Consumer;
import java.util.concurrent.*;
import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;

// Local preview only. One luminance frame at a time goes to ZXing and is discarded.
@SuppressWarnings("deprecation")
final class Scanner extends SurfaceView implements SurfaceHolder.Callback,AutoCloseable {
    private final Activity owner;
    private final Consumer<String> result;
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private Camera camera;
    private boolean closed;
    Scanner(Activity a,Consumer<String> complete){
        super(a);owner=a;result=complete;
        getHolder().addCallback(this);
    }
    @Override public void surfaceCreated(SurfaceHolder holder){
        if(closed)return;
        try{
            int id=0;
            Camera.CameraInfo info=new Camera.CameraInfo();
            for(;id<Camera.getNumberOfCameras();id++){
                Camera.getCameraInfo(id,info);
                if(info.facing==Camera.CameraInfo.CAMERA_FACING_BACK)break;
            }
            camera=Camera.open(id);
            Camera.Parameters params=camera.getParameters();
            Camera.Size choice=null;
            for(Camera.Size s:params.getSupportedPreviewSizes()){
                if(choice==null||Math.abs(s.width-1280)<Math.abs(choice.width-1280))choice=s;
            }
            if(choice!=null)params.setPreviewSize(choice.width,choice.height);
            params.setPreviewFormat(ImageFormat.NV21);
            if(params.getSupportedFocusModes().contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE))
                params.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
            camera.setParameters(params);
            int rotation=owner.getWindowManager().getDefaultDisplay().getRotation()*90;
            camera.setDisplayOrientation((info.orientation-rotation+360)%360);
            camera.setPreviewDisplay(holder);
            camera.startPreview();
            Camera.Size size=camera.getParameters().getPreviewSize();
            ViewGroup.LayoutParams lp=getLayoutParams();
            int available=((View)getParent()).getWidth();
            int height=((View)getParent()).getHeight();
            int w=size.width,h=size.height;
            if((info.orientation-rotation)%180!=0){int tmp=w;w=h;h=tmp;}
            if(available>0&&height>0){
                lp.width=Math.min(available,height*w/h);
                lp.height=lp.width*h/w;
                setLayoutParams(lp);
            }
            next();
        }catch(Exception e){close();result.accept(null);}
    }
    @Override public void surfaceChanged(SurfaceHolder h,int format,int width,int height){}
    @Override public void surfaceDestroyed(SurfaceHolder h){close();}
    private void next(){
        if(closed||camera==null)return;
        camera.setOneShotPreviewCallback((pixels,cam)->{
            if(closed||pixels==null)return;
            Camera.Size s=cam.getParameters().getPreviewSize();
            worker.execute(()->{
                String link=read(pixels,s.width,s.height);
                owner.runOnUiThread(()->{
                    if(closed)return;
                    if(link==null){postDelayed(this::next,140);return;}
                    close();result.accept(link);
                });
            });
        });
    }
    static String read(byte[] pixels,int w,int h){
        try{
            PlanarYUVLuminanceSource image=new PlanarYUVLuminanceSource(pixels,w,h,0,0,w,h,false);
            Result code=new QRCodeReader().decode(new BinaryBitmap(new HybridBinarizer(image)));
            return Link.validate(code.getText());
        }catch(Exception ignored){return null;}
    }
    @Override public void close(){
        closed=true;worker.shutdownNow();
        if(camera!=null){camera.setOneShotPreviewCallback(null);camera.stopPreview();camera.release();camera=null;}
    }
}
