package local.vicephone.companion;

// Per-connection and deliberately ephemeral. Never guess which character spoke.
final class WhatUpAlerts {
    private long event;
    private boolean requested;
    void reset(){event=0;requested=false;}
    boolean request(boolean offered,boolean enabled){
        if(!offered||!enabled||requested)return false;
        requested=true;return true;
    }
    String batch(long id,String[] lines){
        if(!requested||id<=event||id>0xffffffffL||lines.length<1||lines.length>4)return null;
        for(String line:lines)if(line==null||line.isEmpty()||line.length()>640)return null;
        event=id;
        return String.join("\n",lines);
    }
}
