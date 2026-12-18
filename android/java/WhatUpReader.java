package local.vicephone.companion;

import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.BitmapDrawable;
import static local.vicephone.companion.WhatUpArt.*;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.*;
import android.widget.*;
import static android.view.ViewGroup.LayoutParams.*;
import static android.view.Gravity.*;

// Only explicit reader gestures request game input. Reflected PC changes never echo.
final class WhatUpReader extends LinearLayout {
    private static final int SECONDARY=0xff756e73;
    private final FrameLayout action;
    private final BitmapDrawable pattern;
    static final String NOTES="@reminders";
    private String selectedKey="";
    private WhatUpArt.Bubble selected;
    private int listY;
    private static final int[] AVATARS={0xff5d79bf,0xff5569a7,0xff158c91,0xffb86282,0xff8962b4,0xff387da9};
    private final Runnable exit;
    private final TextView label;
    private final LinearLayout body;
    private final ScrollView scroll;
    private WhatUpInbox inbox;
    private String thread="";
    private String account="";
    private int revision=-1;
    private int dp(float v){return Math.round(v*getResources().getDisplayMetrics().density);}
    private LayoutParams box(int w,int h){return new LayoutParams(w,h);}
    private LayoutParams grow(){return new LayoutParams(0,WRAP_CONTENT,1);}
    private GradientDrawable block(int color,float radius){
        GradientDrawable bg=new GradientDrawable();bg.setColor(color);bg.setCornerRadius(dp(radius));return bg;
    }
    private TextView text(String value,int sp,int color,boolean bold){
        TextView t=new TextView(getContext());
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP,sp);t.setTextColor(color);t.setText(value);
        t.setTypeface(Typeface.create(bold?"sans-serif-medium":"sans-serif",Typeface.NORMAL));
        t.setIncludeFontPadding(false);t.setLineSpacing(dp(2),1);return t;
    }
    private LinearLayout group(int axis){
        LinearLayout l=new LinearLayout(getContext());l.setOrientation(axis);return l;
    }
    private void oneLine(TextView v){v.setSingleLine(true);v.setEllipsize(TextUtils.TruncateAt.END);}
    private void click(View v,String hint,Runnable action){
        v.setContentDescription(hint);v.setOnClickListener(b->action.run());v.setFocusable(true);
        TypedValue ripple=new TypedValue();
        getContext().getTheme().resolveAttribute(android.R.attr.selectableItemBackground,ripple,true);
        v.setForeground(getContext().getDrawable(ripple.resourceId));
    }
    // Draw the two small toolbar glyphs in density-independent units.
    private View glyph(boolean pad){
        return new View(getContext()){
            final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
            final Path path=new Path();
            @Override protected void onDraw(Canvas c){
                c.translate(getWidth()/2f,getHeight()/2f);
                c.scale(dp(24)/24f,dp(24)/24f);
                pen.setColor(ACCENT);pen.setStyle(Paint.Style.STROKE);
                pen.setStrokeCap(Paint.Cap.ROUND);pen.setStrokeJoin(Paint.Join.ROUND);
                pen.setStrokeWidth(pad?1.8f:2f);path.reset();
                if(pad){
                    path.moveTo(-5,-7);path.lineTo(5,-7);
                    path.cubicTo(10,-7,11,-2,12,5);path.cubicTo(12,10,9,10,5,5);
                    path.lineTo(-5,5);path.cubicTo(-9,10,-12,10,-12,5);
                    path.cubicTo(-11,-2,-10,-7,-5,-7);path.close();
                    c.drawLine(-8,-1,-3,-1,pen);c.drawLine(-5.5f,-3.5f,-5.5f,1.5f,pen);
                    c.drawPoint(4,0,pen);c.drawPoint(7,-2.5f,pen);
                }else{path.moveTo(4,-9);path.lineTo(-5,0);path.lineTo(4,9);}
                c.drawPath(path,pen);
            }
        };
    }
    private final java.util.function.Consumer<String> navigate;
    WhatUpReader(Context ctx,Runnable close,Runnable controls,java.util.function.Consumer<String> navigate){
        super(ctx);this.navigate=navigate;exit=close;setOrientation(VERTICAL);setClickable(true);
        setBackgroundColor(PAPER);
        LinearLayout bar=group(HORIZONTAL);
        bar.setGravity(CENTER_VERTICAL);
        bar.setBackgroundColor(PAPER);
        pattern=WhatUpArt.wallpaper(getResources());
        View left=glyph(false);click(left,"Back",this::back);
        bar.addView(left,box(dp(54),dp(52)));
        label=text("WhatUp",19,INK,true);label.setTextScaleX(1.075f);label.setTypeface(Typeface.DEFAULT_BOLD);label.setGravity(CENTER);oneLine(label);bar.addView(label,grow());
        action=new FrameLayout(ctx);click(action,"Game controls",controls);
        bar.addView(action,box(dp(54),dp(52)));addView(bar,box(MATCH_PARENT,WRAP_CONTENT));
        View rule=new View(ctx);rule.setBackgroundColor(0xffddd8d5);addView(rule,box(MATCH_PARENT,dp(1)));
        scroll=new ScrollView(ctx);scroll.setFillViewport(true);scroll.setVerticalScrollBarEnabled(true);
        body=group(VERTICAL);scroll.addView(body,new ScrollView.LayoutParams(MATCH_PARENT,WRAP_CONTENT));
        addView(scroll,new LayoutParams(MATCH_PARENT,0,1));
    }
    void open(WhatUpInbox book,String key){
        if(!thread.isEmpty()||key.isEmpty())listY=0;
        change(book,key);
    }
    private void change(WhatUpInbox book,String key){
        selected=null;selectedKey="";
        thread=key;account=book.owner;revision=-1;refresh(book);
    }
    void reflect(WhatUpInbox book,String key){
        if(!showingReminders()&&!thread.equals(key)&&(key.isEmpty()||book.threads.containsKey(key)))change(book,key);
    }
    boolean showingReminders(){return NOTES.equals(thread);}
    void back(){
        if(thread.isEmpty()||NOTES.equals(thread))exit.run();else {change(inbox,"");navigate.accept("");}
    }
    void refresh(WhatUpInbox book){
        if(book==inbox&&revision==book.changes)return;
        boolean following=revision==-1||!scroll.canScrollVertically(1);
        int y=revision==-1?(thread.isEmpty()?listY:0):scroll.getScrollY();
        if(!account.isEmpty()&&!book.owner.isEmpty()&&!account.equals(book.owner)){
            thread="";listY=0;selectedKey="";
        }
        if(!book.owner.isEmpty())account=book.owner;
        inbox=book;
        boolean notes=NOTES.equals(thread);
        if(book.ready&&revision>=0&&!notes&&!book.threads.containsKey(thread))thread="";
        revision=book.changes;
        WhatUpInbox.Thread chat=book.threads.get(thread);
        label.setText(notes?"Reminders":chat==null?"WhatUp":chat.title);
        selected=null;
        action.removeAllViews();
        View face=chat==null?glyph(true):avatar(chat,16);
        face.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        action.addView(face,new FrameLayout.LayoutParams(dp(32),dp(32),CENTER));
        action.setContentDescription(chat==null?"Game controls":chat.title+" · Game controls");
        body.removeAllViews();body.setPadding(0,0,0,dp(20));
        if(chat==null)scroll.setBackgroundColor(PAPER);else scroll.setBackground(pattern);
        if(notes){
            scroll.setBackground(pattern);
            body.setPadding(dp(14),dp(10),dp(14),dp(20));
            if(book.reminders==null||book.reminders.isEmpty()){
                TextView hint=text(book.reminders==null?"Open the phone in game to sync reminders":"No notifications",17,SECONDARY,false);
                hint.setGravity(CENTER);hint.setPadding(dp(12),dp(30),dp(12),dp(30));body.addView(hint);
            }else for(WhatUpInbox.Reminder note:book.reminders){
                LinearLayout card=group(VERTICAL);card.setBackground(block(0xfaffffff,17));
                card.setPadding(dp(18),dp(13),dp(18),dp(14));
                card.addView(text(note.title,17,INK,true));
                TextView line=text(note.body,16,SECONDARY,false);
                line.setPadding(0,dp(4),0,0);card.addView(line);
                LayoutParams params=box(MATCH_PARENT,WRAP_CONTENT);params.bottomMargin=dp(9);body.addView(card,params);
            }
        }else if(!book.ready||book.threads.isEmpty()||(!thread.isEmpty()&&chat==null)){
            TextView empty=text(book.ready&&thread.isEmpty()?"No conversations yet":"Loading conversations…",17,SECONDARY,false);
            empty.setGravity(CENTER);empty.setPadding(dp(20),dp(56),dp(20),dp(30));body.addView(empty);
        } else if(chat==null){
            for(WhatUpInbox.Thread item:book.threads.values())summary(item);
        }else{
            body.setPadding(dp(12),dp(5),dp(12),dp(20));
            for(int i=0;i<chat.lines.size();++i)bubble(chat,i);
        }
        // Keep a reader's place if they scrolled up to read older messages.
        final int generation=revision;
        final String page=thread;
        // A fresh measurement is required before scrolling to the newest bubble.
        body.addOnLayoutChangeListener(new OnLayoutChangeListener(){
            @Override public void onLayoutChange(View view,int l,int t,int r,int b,int x,int y0,int x2,int y2){
                view.removeOnLayoutChangeListener(this);
                if(generation==revision&&thread.equals(page))
                    scroll.scrollTo(0,chat!=null&&following?body.getHeight():y);
            }
        });
    }
    private TextView avatar(WhatUpInbox.Thread item,int sp){
        TextView avatar=text("",sp,Color.WHITE,true);
        avatar.setGravity(CENTER);
        if("020f180b".equals(item.id)){
            avatar.setBackground(WhatUpArt.icon(getResources(),"cap"));
        }else{
            int tint=AVATARS[Math.floorMod(item.id.hashCode(),AVATARS.length)];
            avatar.setBackground(block(tint,28));
            avatar.setText(item.title.substring(0,item.title.offsetByCodePoints(0,1)).toUpperCase(java.util.Locale.ROOT));
        }
        return avatar;
    }
    private void summary(WhatUpInbox.Thread item){
        LinearLayout row=group(HORIZONTAL);row.setGravity(CENTER_VERTICAL);
        row.setPadding(dp(16),dp(15),dp(17),dp(15));
        row.addView(avatar(item,23),box(dp(50),dp(50)));
        LinearLayout lines=group(VERTICAL);lines.setPadding(dp(14),0,dp(8),0);
        TextView who=text(item.title,18,INK,true);oneLine(who);lines.addView(who);
        WhatUpInbox.Message message=item.last();
        String prefix=message.mine?"You: ":item.title.equals(message.sender)?"":message.sender+": ";
        TextView snippet=text(prefix+message.body,15,SECONDARY,false);
        snippet.setPadding(0,dp(4),0,0);oneLine(snippet);lines.addView(snippet);row.addView(lines,grow());
        if(item.unread){
            View dot=new View(getContext());dot.setBackground(block(0xffed5149,6));
            dot.setContentDescription("Unread in game");
            LayoutParams badge=box(dp(11),dp(11));badge.rightMargin=dp(12);row.addView(dot,badge);
        }
        row.addView(text("›",24,0xff9caab5,false));
        click(row,item.title+", "+snippet.getText(),()->{listY=scroll.getScrollY();change(inbox,item.id);navigate.accept(item.id);});
        body.addView(row,box(MATCH_PARENT,WRAP_CONTENT));
        View line=new View(getContext());line.setBackgroundColor(0xffdce4eb);
        LayoutParams p=box(MATCH_PARENT,Math.max(1,dp(.65f)));p.leftMargin=dp(80);body.addView(line,p);
    }
    private LinearLayout place(WhatUpInbox.Message message){
        LinearLayout card=group(HORIZONTAL);card.setGravity(CENTER_VERTICAL);
        GradientDrawable bg=block(0x08000000,8);
        bg.setStroke(dp(1.35f),0xffd7d1ce);card.setBackground(bg);
        card.setPadding(dp(5),dp(7),dp(9),dp(7));card.setMinimumHeight(dp(65));
        ImageView mark=new ImageView(getContext());
        mark.setImageDrawable(WhatUpArt.icon(getResources(),message.symbol));
        card.addView(mark,box(dp(46),dp(46)));
        TextView name=text(message.place,19,INK,true);name.setTextScaleX(1.075f);name.setTypeface(Typeface.DEFAULT_BOLD);
        name.setPadding(dp(5),0,0,0);card.addView(name,grow());
        return card;
    }
    private void bubble(WhatUpInbox.Thread chat,int index){
        WhatUpInbox.Message m=chat.lines.get(index);
        boolean start=index==0||!chat.lines.get(index-1).sender.equals(m.sender);
        // In a direct conversation the toolbar already names the other person.
        if(start&&!m.mine&&!chat.title.equals(m.sender)){
            TextView who=text(m.sender,13,SECONDARY,true);
            who.setPadding(dp(21),dp(10),dp(8),0);body.addView(who,box(MATCH_PARENT,WRAP_CONTENT));
        }
        final String key=chat.id+"/"+index+"/"+m.body;
        final float density=getResources().getDisplayMetrics().density;
        final WhatUpArt.Bubble shape=new WhatUpArt.Bubble(m.mine,density);
        final int width=getWidth()>0?getWidth():getResources().getDisplayMetrics().widthPixels;
        final int limit=Math.round(width*.862f);
        final int left=dp(m.mine?15:23),right=dp(m.mine?23:15);
        LinearLayout row=group(VERTICAL);row.setBackground(shape);
        row.setPadding(left,dp(13),right,dp(13));
        if(key.equals(selectedKey)){shape.select(true);selected=shape;}
        row.setFocusable(true);row.setContentDescription(m.sender+", "+m.body+
            (m.place.isEmpty()?"":", "+m.place));
        row.setOnClickListener(v->{
            if(selected!=null)selected.select(false);
            if(selected==shape){selected=null;selectedKey="";}
            else{shape.select(true);selected=shape;selectedKey=key;}
        });
        row.setOnLongClickListener(v->{
            PopupMenu menu=new PopupMenu(getContext(),v);
            menu.getMenu().add(android.R.string.copy).setOnMenuItemClickListener(item->{
                android.content.ClipboardManager clipboard=getContext().getSystemService(android.content.ClipboardManager.class);
                clipboard.setPrimaryClip(android.content.ClipData.newPlainText("WhatUp",m.body));
                return true;
            });
            menu.show();return true;
        });
        boolean emoji=m.body.codePointCount(0,m.body.length())==1&&m.body.codePointAt(0)>=0x1f000;
        TextView line=text(m.body,emoji?23:20,INK,false);
        if(!emoji)line.setTextScaleX(1.075f);
        line.setMaxWidth(Math.max(dp(120),limit-left-right));
        line.setBreakStrategy(android.text.Layout.BREAK_STRATEGY_SIMPLE);
        line.setTextDirection(TEXT_DIRECTION_FIRST_STRONG);
        row.addView(line,box(WRAP_CONTENT,WRAP_CONTENT));
        if(!m.attachment.isEmpty()){
            TextView detail=text(m.attachment+" · View in game",14,ACCENT,true);
            detail.setPadding(0,dp(8),0,0);row.addView(detail);
        }
        if(!m.place.isEmpty()){
            LayoutParams card=box(MATCH_PARENT,WRAP_CONTENT);card.topMargin=dp(10);
            row.addView(place(m),card);
        }
        LayoutParams p=box(m.place.isEmpty()?WRAP_CONTENT:limit,WRAP_CONTENT);
        p.gravity=m.mine?END:START;p.topMargin=dp(7);body.addView(row,p);
    }
}
