package local.vicephone.companion;
final class WhatUpTest {
    public static void main(String[] args) {
        WhatUpAlerts alert=new WhatUpAlerts();
        String[] x={"sample","second"};
        assert alert.batch(1,x)==null;
        assert !alert.request(true,false);
        assert !alert.request(false,true);
        assert alert.request(true,true);
        assert !alert.request(true,true);
        assert alert.batch(1,x).equals("sample\nsecond");
        assert alert.batch(1,x)==null;
        assert alert.batch(2,new String[0])==null;
        assert alert.batch(2,new String[]{"x".repeat(641)})==null;
        assert alert.batch(2,new String[]{"ok"}).equals("ok");
        alert.reset();
        assert alert.batch(3,x)==null;
        assert alert.request(true,true);
        assert alert.batch(1,x)!=null;
        System.out.println("WhatUp test OK");
    }
}
