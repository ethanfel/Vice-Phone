package local.vicephone.companion;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import org.json.*;

// Owned by Link on the main looper. No preference file, log or JavaScript API
// contains message text. Publish one complete revision or none at all.
final class WhatUpInbox {
    static final class Message {
        final String sender,body,place,symbol,attachment;
        final boolean mine;
        Message(String who,boolean outgoing,String text,JSONObject card){
            sender=who;mine=outgoing;body=text;
            String name=card==null?"":card.optString("place","").trim();
            place=name.length()<=120?name:"";
            String kind=card==null?"":card.optString("attachment","");
            attachment="post".equals(kind)?"Shared post":"card".equals(kind)?"Shared card":"";
            symbol=card==null?"":card.optString("symbol","");
        }
    }
    static final class Thread {
        final String id,title;
        boolean unread;
        final ArrayList<Message> lines=new ArrayList<>();
        Thread(String key,String label){id=key;title=label;}
        Message last(){return lines.get(lines.size()-1);}
    }
    static final class Reminder{
        final String title,body;
        Reminder(String title,String body){this.title=title;this.body=body;}
    }
    volatile boolean offered;
    ArrayList<Reminder> reminders,pendingReminders;
    boolean ready;
    String owner="";
    LinkedHashMap<String,Thread> threads=new LinkedHashMap<>();
    private LinkedHashMap<String,Thread> staging;
    private long revision;
    private int next,count;
    int changes;
    void clear(){
        reminders=pendingReminders=null;staging=null;revision=0;next=count=0;
        if(!owner.isEmpty()||ready){owner="";ready=false;threads=new LinkedHashMap<>();changes++;}
    }
    void reset(){offered=false;clear();}
    private static String field(JSONArray a,int i,int max)throws JSONException{
        String v=a.getString(i);
        if(v.isEmpty()||v.length()>max)throw new JSONException("Invalid WhatUp field");
        return v;
    }
    void packet(JSONObject data)throws JSONException{
        if(!offered)return;
        long id=data.getLong("whatUpBook");
        if(id==0){clear();return;}
        int part=data.getInt("part");
        String who=data.getString("owner");
        if(id<1||id>0xffffffffL||!("072b3ff4".equals(who)||"d058819f".equals(who)))return;
        if(part==0){
            if(!who.equals(owner))clear();
            pendingReminders=null;owner=who;revision=id;next=count=0;staging=new LinkedHashMap<>();
        }
        if(staging==null||revision!=id||next!=part||!owner.equals(who)){staging=null;return;}
        JSONArray notes=data.optJSONArray("reminders");
        if(notes!=null){
            if(pendingReminders==null)pendingReminders=new ArrayList<>();
            if(notes.length()+pendingReminders.size()>32){staging=null;return;}
            for(int i=0;i<notes.length();i++){
                JSONArray item=notes.getJSONArray(i);
                pendingReminders.add(new Reminder(field(item,0,100),field(item,1,204)));
            }
        }
        JSONArray rows=data.getJSONArray("rows");
        if(count+rows.length()>5280||part>5280){staging=null;return;}
        for(int i=0;i<rows.length();++i){
            JSONArray row=rows.getJSONArray(i);
            String key=field(row,0,8),title=field(row,1,125);
            if(!key.matches("[0-9a-f]{8}"))throw new JSONException("Invalid conversation");
            Thread thread=staging.computeIfAbsent(key,k->new Thread(k,title));
            JSONObject meta=row.optJSONObject(5);
            if(meta!=null&&meta.optBoolean("unread"))thread.unread=true;
            thread.lines.add(new Message(field(row,2,76),row.getBoolean(3),field(row,4,1030),row.optJSONObject(5)));
        }
        count+=rows.length();next++;
        if(data.getBoolean("done")){threads=staging;reminders=pendingReminders;pendingReminders=null;staging=null;ready=true;changes++;}
    }
}
