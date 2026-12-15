package local.vicephone.companion;

public final class PhoneSyncTest {
    static void expect(String expected,String actual){
        if(!java.util.Objects.equals(expected,actual))
            throw new AssertionError("Expected "+expected+", got "+actual);
    }
    static PhoneSync opened(){
        PhoneSync s=new PhoneSync();
        s.configure(true,true);
        s.enter(100);
        expect("open",s.sample(200,true,false,null,false,false));
        expect(null,s.sample(500,true,false,null,false,false));
        expect(null,s.sample(600,true,true,null,false,false));
        return s;
    }
    public static void main(String[] args){
        PhoneSync s=opened();
        s.leave(true,1000);
        expect(null,s.sample(1700,true,true,null,false,false));
        expect("back",s.sample(3700,true,true,null,false,false));
        expect(null,s.sample(3800,true,true,true,true,false));
        s.sample(4000,true,false,null,false,false);
        s.enter(5000);
        expect("open",s.sample(5400,true,false,null,false,false));
        expect(null,s.sample(5600,true,false,null,false,false));
        s=opened();
        s.leave(false,1000);
        s.enter(1100);
        expect(null,s.sample(1800,true,true,null,true,false));
        expect(null,s.sample(2500,true,false,null,false,false));
        s=opened();
        s.manual("gridSelect",3100);
        s.leave(false,3500);
        expect("back",s.sample(4000,true,true,false,false,false));
        expect(null,s.sample(4800,true,true,false,false,false));
        expect(null,s.sample(4900,true,true,null,false,false));
        expect("back",s.sample(5000,true,true,true,false,false));
        expect(null,s.sample(6100,true,true,true,false,false));
        s=opened();
        s.manual("options",3700);
        s.leave(true,4200);
        expect(null,s.sample(5000,true,true,null,false,false));
        expect(null,s.sample(9000,true,true,true,true,false));
        s=opened();
        s.leave(false,3700);
        expect(null,s.sample(4200,false,true,true,true,false));
        expect(null,s.sample(4300,true,true,true,true,false));
        s=opened();
        s.leave(true,3700);
        s.reset();
        expect(null,s.sample(4200,true,true,true,true,false));
        s=new PhoneSync();
        s.configure(true,false);
        s.enter(100);
        expect(null,s.sample(800,true,false,null,false,false));
        s.leave(false,1000);
        s.enter(1800);
        expect(null,s.sample(2300,true,false,null,false,false));
        s.leave(true,3000);
        s.enter(3500);
        expect("open",s.sample(4200,true,false,null,false,false));
        s=new PhoneSync();
        s.configure(true,true);
        s.enter(100);
        expect(null,s.sample(600,true,true,null,false,false));
        s.leave(true,4000);
        expect(null,s.sample(4600,true,true,true,true,false));
        s.enter(5000);
        expect(null,s.sample(5700,true,null,null,false,false));
        expect(null,s.sample(6500,true,false,null,false,false));
        s.leave(false,7000);
        s.enter(8000);
        s.configure(false,false);
        expect(null,s.sample(8500,true,false,null,false,false));
        s=opened();
        s.manual("answer",700);
        s.leave(false,1000);
        expect(null,s.sample(4000,true,true,true,true,false));
        s=opened();
        s.manual("select",3000);
        s.leave(true,3400);
        expect(null,s.sample(3800,true,true,false,false,true));
        expect("back",s.sample(4000,true,true,false,false,false));
        s.enter(4500);
        expect(null,s.sample(5000,true,true,true,true,false));
        s=new PhoneSync();
        s.configure(true,true);
        s.enter(300);
        expect(null,s.sample(7500,true,false,null,false,true));
        expect("open",s.sample(7700,true,false,null,false,false));
        s=new PhoneSync();
        s.configure(true,true);
        s.enter(300);
        expect(null,s.sample(11000,true,false,null,false,false));
        s.leave(false,11200);
        s.enter(11400);
        expect("open",s.sample(11360,true,false,null,false,false));
        System.out.println("Phone sync transition tests passed");
    }
}
