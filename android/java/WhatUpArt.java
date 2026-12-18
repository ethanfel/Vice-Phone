package local.vicephone.companion;

import android.content.res.Resources;
import android.graphics.*;
import android.graphics.drawable.*;

// Native shapes keep the chat theme crisp at different Android display scales.
final class WhatUpArt {
    static final int PAPER=0xfffffcfa, INK=0xff332d30, ACCENT=0xff4265ae;

    static final class Bubble extends Drawable {
        final boolean mine;
        final float unit;
        final Path path=new Path();
        final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        boolean picked;
        Bubble(boolean own,float scale){mine=own;unit=scale;paint.setStrokeJoin(Paint.Join.ROUND);}
        void select(boolean on){picked=on;invalidateSelf();}
        @Override protected void onBoundsChange(Rect b) {
            float w=b.width()/unit, h=b.height()/unit;
            float l=9, t=1.5f, r=w-1.5f, bottom=h-1.5f;
            float a=Math.min(10,(bottom-t)/3);
            path.rewind();
            path.moveTo(l+a,t);path.lineTo(r-a,t);
            path.quadTo(r,t,r,t+a);
            path.lineTo(r,bottom-a);path.quadTo(r,bottom,r-a,bottom);
            path.lineTo(1.5f,bottom);path.lineTo(l,bottom-14);
            path.lineTo(l,t+a);path.quadTo(l,t,l+a,t);path.close();
        }
        @Override public void draw(Canvas c){
            Rect b=getBounds();c.save();c.translate(mine?b.right:b.left,b.top);c.scale(mine?-unit:unit,unit);
            paint.setStyle(Paint.Style.FILL);paint.setColor(mine?0xffdce0f0:PAPER);c.drawPath(path,paint);
            if(picked){paint.setStyle(Paint.Style.STROKE);paint.setColor(ACCENT);paint.setStrokeWidth(1.7f);c.drawPath(path,paint);}
            c.restore();
        }
        @Override public int getOpacity(){return PixelFormat.TRANSLUCENT;}
        @Override public void setAlpha(int a){paint.setAlpha(a);}
        @Override public void setColorFilter(ColorFilter f){paint.setColorFilter(f);}
    }

    private static void color(Paint p,int c){p.setColor(c);p.setStyle(Paint.Style.FILL);}
    private static void edge(Paint p,int c,float width){
        p.setColor(c);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(width);
        p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);
    }
    private static void drawFace(Canvas c,Paint p){
        // Original contact illustration based on the red cap and lilac badge in the reference.
        color(p,0xffbbadcf);c.drawCircle(32,32,32,p);
        int hair=0xff352032,skin=0xffd18c56;
        color(p,hair);c.drawOval(10,9,54,55,p);c.drawOval(16,21,49,60,p);
        color(p,skin);c.drawOval(12,27,22,42,p);c.drawOval(44,27,54,42,p);
        c.drawOval(17,17,48,55,p);
        color(p,0xffefa66b);c.drawOval(22,20,47,51,p);
        color(p,0xff862532);c.drawRoundRect(14,5,50,27,14,14,p);
        color(p,0xffae3941);c.drawOval(23,5,49,24,p);
        color(p,0xffffd477);c.drawCircle(37,13,5.2f,p);
        color(p,hair);c.save();c.rotate(8,33,23);c.drawOval(14,19,56,28,p);c.restore();
        color(p,0xff542436);c.drawOval(15,18,53,24,p);
        color(p,hair);c.drawRoundRect(18,28,32,36,4,4,p);c.drawRoundRect(36,28,49,36,4,4,p);
        c.drawRect(30,29,39,32,p);
        edge(p,0xffeed9cb,1.5f);c.drawLine(23,33,26,30,p);c.drawLine(40,33,43,30,p);
        color(p,hair);c.drawOval(23,38,44,51,p);
        color(p,0xfffff8e6);c.drawRoundRect(26,41,41,46,3,3,p);
        color(p,0xffb16a4e);c.drawOval(30,34,38,40,p);
        color(p,hair);c.drawOval(22,37,32,42,p);c.drawOval(36,37,46,42,p);
    }
    private static void marker(Canvas c,Paint p,String kind){
        if("jetty".equals(kind)){
            edge(p,0xff66555a,1.5f);
            for (int i=0;i<4;i++){
                c.drawArc(3,3,61,61,-31,62,false,p);
                c.drawArc(8,8,56,56,-31,62,false,p);
                c.drawLine(52.6f,19.65f,56.9f,17.1f,p);c.drawLine(52.6f,44.35f,56.9f,46.9f,p);
                c.rotate(90,32,32);
            }
            color(p,0xffe96986);c.drawCircle(32,32,18,p);
            edge(p,INK,1.5f);c.drawCircle(32,32,18,p);
            color(p,INK);
            for(int y=0;y<2;y++)for(int x=0;x<3;x++)c.drawRoundRect(19+x*9,23+y*10,26+x*9,31+y*10,1,1,p);
        }else if("trailer".equals(kind)){
            color(p,0xffd7e4b7);c.drawRoundRect(11,12,52,53,8,8,p);
            edge(p,INK,2);c.drawRoundRect(11,12,52,53,8,8,p);
            color(p,INK);c.drawRect(17,22,46,37,p);c.drawCircle(24,40,3,p);c.drawCircle(42,40,3,p);
            c.drawRect(14,35,22,38,p);
            color(p,0xffd7e4b7);c.drawRect(20,25,26,31,p);c.drawRect(28,25,34,31,p);c.drawRect(37,26,41,37,p);
            color(p,INK);c.drawRoundRect(42,9,57,29,4,4,p);
            color(p,0xffe7edcc);p.setTextSize(15);p.setFakeBoldText(true);c.drawText("$",45,24,p);
        }else{
            color(p,ACCENT);c.drawCircle(32,25,16,p);
            Path q=new Path();q.moveTo(18,33);q.lineTo(32,55);q.lineTo(46,33);q.close();c.drawPath(q,p);
            color(p,PAPER);c.drawCircle(32,25,6,p);
        }
    }
    static BitmapDrawable icon(Resources res,String type){
        int size=Math.round(res.getDisplayMetrics().density*52);
        Bitmap bmp=Bitmap.createBitmap(size,size,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(bmp);c.scale(size/64f,size/64f);
        Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        if("cap".equals(type))drawFace(c,p);else marker(c,p,type);
        return new BitmapDrawable(res,bmp);
    }

    // One small repeating sheet of hand-drawn line icons per reader.
    static BitmapDrawable wallpaper(Resources res){
        int w=Math.round(res.getDisplayMetrics().density*260);
        Bitmap tile=Bitmap.createBitmap(w,w,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(tile);c.drawColor(0xfff0ece8);c.scale(w/260f,w/260f);
        Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);edge(p,0xffddd8d4,.82f);
        // Wrap motifs at the edges of the tile.
        for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++){
            c.save();c.translate(260*i,260*j);
            motif(c,p,27,21,18,0);motif(c,p,84,29,-17,1);
            motif(c,p,145,16,24,2);motif(c,p,203,32,15,3);motif(c,p,250,27,-32,4);
            motif(c,p,56,79,-22,5);motif(c,p,106,82,28,6);
            motif(c,p,162,70,-38,4);motif(c,p,224,86,17,7);
            motif(c,p,10,127,13,1);motif(c,p,71,143,-27,3);motif(c,p,131,129,20,7);
            motif(c,p,184,133,17,5);motif(c,p,237,135,33,0);
            motif(c,p,32,197,-31,6);motif(c,p,93,191,25,0);
            motif(c,p,143,190,-14,2);motif(c,p,202,192,-17,1);motif(c,p,255,194,16,2);
            motif(c,p,66,236,-22,4);motif(c,p,172,236,16,6);motif(c,p,227,239,-17,5);
            int[][] stars={{5,59},{44,53},{79,53},{119,34},{145,47},{188,83},{18,89},{82,104},{153,99},{251,105},
                {36,151},{56,175},{103,151},{155,154},{215,166},{10,167},{121,221},{77,215},{133,247},{199,221},{31,239}};
            for(int[] at:stars){star(c,p,at[0],at[1],5+(at[0]%4));}
            c.restore();
        }
        BitmapDrawable bg=new BitmapDrawable(res,tile);bg.setTileModeXY(Shader.TileMode.REPEAT,Shader.TileMode.REPEAT);
        return bg;
    }
    private static void star(Canvas c,Paint p,float x,float y,float r){
        Path q=new Path();
        for(int n=0;n<10;n++){
            double a=n*Math.PI/5-.48*Math.PI+x;
            float v=n%2==0?r:r*.46f;
            float u=x+(float)Math.cos(a)*v,w=y+(float)Math.sin(a)*v;
            if(n==0)q.moveTo(u,w);else q.lineTo(u,w);
        }
        q.close();c.drawPath(q,p);
    }
    private static void motif(Canvas c,Paint p,float x,float y,float tilt,int type){
        c.save();c.translate(x,y);c.rotate(tilt);Path q=new Path();
        switch(type){
        case 0:
            c.drawRoundRect(-17,-9,17,9,1,1,p);c.drawRect(-14,-6,14,6,p);c.drawCircle(0,0,6,p);break;
        case 1:
            q.moveTo(-2,24);q.quadTo(8,7,0,-12);q.quadTo(3,5,-7,24);q.close();c.drawPath(q,p);
            c.translate(0,-12);
            for(int n=0;n<5;n++){
                c.save();c.rotate(-38+n*61);q.rewind();q.moveTo(0,0);q.quadTo(8,-16,23,-6);
                q.quadTo(11,-8,0,0);c.drawPath(q,p);c.restore();
            }break;
        case 2:
            for(int n=0;n<7;n++){
                q.rewind();q.moveTo(-3,-6);q.quadTo(-6,-14,0,-22);q.quadTo(6,-14,3,-6);
                c.drawPath(q,p);c.rotate(360f/7);
            }c.drawCircle(0,0,4,p);break;
        case 3:
            c.drawRoundRect(-16,-11,16,11,3,3,p);c.drawCircle(2,0,7,p);c.drawCircle(2,0,4,p);
            c.drawRect(-11,-15,-3,-11,p);c.drawRoundRect(-13,-7,-9,-5,1,1,p);break;
        case 4:
            c.drawRoundRect(-13,-5,13,5,5,5,p);c.drawLine(0,-5,0,5,p);break;
        case 5:
            c.drawRoundRect(-15,-12,15,12,2,2,p);c.drawRect(-12,-9,12,6,p);
            c.drawCircle(0,-2,6,p);c.drawLine(-6,-2,6,-2,p);c.drawLine(0,-8,0,4,p);break;
        case 6:
            c.drawCircle(-10,1,8,p);c.drawCircle(10,1,8,p);c.drawLine(-2,1,2,1,p);
            c.drawLine(-18,-1,-15,-11,p);c.drawLine(18,-1,15,-11,p);break;
        case 7:
            c.drawRoundRect(-11,-16,11,16,5,5,p);
            c.drawLine(-11,-10,11,-10,p);c.drawLine(-11,10,11,10,p);
            c.drawCircle(-4,-2,2,p);c.drawCircle(4,-2,2,p);c.drawArc(-6,0,6,6,12,156,false,p);break;
        }
        c.restore();
    }
}
