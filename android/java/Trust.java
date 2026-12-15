package local.vicephone.companion;

import android.content.Context;
import android.security.keystore.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.security.*;
import javax.crypto.*;
import javax.crypto.spec.*;
import okio.ByteString;
import org.json.JSONObject;

// Counterpart of src/trust.rs. The saved signing key never needs to leave Android Keystore.
final class Trust {
    private static final String ALIAS="local.vicephone.pc.v1";
    private static final String MAC="HmacSHA256";
    private static final String STORE="AndroidKeyStore";
    private final String mode,nonce;
    private final SecretKey root;
    private SecretKey up,down;
    private byte[] next;
    private long sent,received;
    private static KeyStore keys()throws GeneralSecurityException,java.io.IOException{
        KeyStore ks=KeyStore.getInstance(STORE);ks.load(null);return ks;
    }
    static String saved(Context c){
        return c.getSharedPreferences("pc",0).getString("address",null);
    }
    static void forget(Context c){
        c.getSharedPreferences("pc",0).edit().clear().apply();
        try{keys().deleteEntry(ALIAS);}catch(Exception ignored){}
    }
    static SecretKey savedKey()throws Exception{
        SecretKey k=(SecretKey)keys().getKey(ALIAS,null);
        if(k==null)throw new GeneralSecurityException();
        return k;
    }
    static byte[] derive(SecretKey k,String text)throws GeneralSecurityException{
        Mac m=Mac.getInstance(MAC);m.init(k);
        return m.doFinal(("vice-phone/1/"+text).getBytes(StandardCharsets.US_ASCII));
    }
    Trust(String token)throws Exception{
        mode=token==null?"resume":"add";
        root=token==null?savedKey():new SecretKeySpec(ByteString.decodeHex(token).toByteArray(),MAC);
        byte[] rnd=new byte[16];new SecureRandom().nextBytes(rnd);
        nonce=ByteString.of(rnd).hex();
    }
    String hello(){return mode+":"+nonce;}
    String challenge(JSONObject data)throws Exception{
        if(up!=null)throw new GeneralSecurityException();
        String pc=data.getString("challenge");
        if(!pc.matches("[0-9a-f]{32}"))throw new GeneralSecurityException();
        String id=mode+"/"+nonce+"/"+pc;
        if(!MessageDigest.isEqual(derive(root,"pc/"+id),ByteString.decodeHex(data.getString("proof")).toByteArray()))
            throw new GeneralSecurityException();
        up=new SecretKeySpec(derive(root,"up/"+id),"AES");
        down=new SecretKeySpec(derive(root,"down/"+id),"AES");
        if(mode.equals("add"))next=derive(root,"remember/"+id);
        return "confirm:"+ByteString.of(derive(root,"phone/"+id)).hex();
    }
    void save(Context c,String address)throws Exception{
        if(next!=null){
            KeyProtection policy=new KeyProtection.Builder(KeyProperties.PURPOSE_SIGN)
                .setDigests(KeyProperties.DIGEST_SHA256).build();
            keys().setEntry(ALIAS,new KeyStore.SecretKeyEntry(new SecretKeySpec(next,MAC)),policy);
            java.util.Arrays.fill(next,(byte)0);next=null;
        }
        c.getSharedPreferences("pc",0).edit().putString("address",address).apply();
    }
    private static byte[] crypt(int mode,SecretKey k,long count,byte[] bytes)throws GeneralSecurityException{
        if(k==null||count<0)throw new GeneralSecurityException();
        Cipher c=Cipher.getInstance("AES/GCM/NoPadding");
        c.init(mode,k,new GCMParameterSpec(128,ByteBuffer.allocate(12).putInt(0).putLong(count).array()));
        return c.doFinal(bytes);
    }
    ByteString encrypt(String s)throws GeneralSecurityException{
        return ByteString.of(crypt(Cipher.ENCRYPT_MODE,up,sent++,s.getBytes(StandardCharsets.UTF_8)));
    }
    String decrypt(ByteString b)throws GeneralSecurityException{
        return new String(crypt(Cipher.DECRYPT_MODE,down,received++,b.toByteArray()),StandardCharsets.UTF_8);
    }
}
