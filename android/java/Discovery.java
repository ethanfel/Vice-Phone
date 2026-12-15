package local.vicephone.companion;

import android.content.Context;
import android.net.wifi.WifiManager;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.function.Consumer;
import javax.crypto.SecretKey;
import okio.ByteString;

// Only wait for a signed advertisement while the last known address is unavailable.
final class Discovery implements AutoCloseable {
    private volatile boolean closed;
    private volatile DatagramSocket socket;
    Discovery(Context context,Consumer<String> found){
        new Thread(()->listen(context,found),"VicePhoneDiscovery").start();
    }
    static String check(String packet,String ip,SecretKey key)throws Exception{
        if(!packet.matches("VP1 [0-9a-f]{64} [0-9]{4,5}"))return null;
        String address=ip+":"+packet.substring(69);
        if(!Link.validAddress(address))return null;
        byte[] proof=ByteString.decodeHex(packet.substring(4,68)).toByteArray();
        return MessageDigest.isEqual(Trust.derive(key,"discover/"+address),proof)?address:null;
    }
    private void listen(Context context,Consumer<String> found){
        WifiManager.MulticastLock lock=null;
        try(DatagramSocket udp=new DatagramSocket(17890)){
            socket=udp;if(closed)return;
            SecretKey key=Trust.savedKey();
            WifiManager wifi=context.getSystemService(WifiManager.class);
            if(wifi!=null){lock=wifi.createMulticastLock("vice-phone");lock.acquire();}
            byte[] buf=new byte[112];
            while(!closed){
                DatagramPacket p=new DatagramPacket(buf,buf.length);
                udp.receive(p);
                if(closed)return;
                String addr=check(new String(buf,0,p.getLength(),StandardCharsets.US_ASCII),
                    p.getAddress().getHostAddress(),key);
                if(addr!=null)found.accept(addr);
            }
        }catch(Exception ignored){
            // Broadcast can be unavailable. The saved address is always tried independently.
        }finally{if(lock!=null&&lock.isHeld())lock.release();}
    }
    @Override public void close(){closed=true;DatagramSocket s=socket;if(s!=null)s.close();}
}
