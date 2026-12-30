package cl.lukas.pandalink;
import java.nio.ByteBuffer;
import javax.crypto.*;
import javax.crypto.spec.*;
import java.security.SecureRandom;
class Packet {
 static int bpm(byte[] d){
  if(d==null||d.length<2||(d[0]&6)==4)return 0;
  int v=d[1]&255;
  if((d[0]&1)!=0){if(d.length<3)return 0;v|=(d[2]&255)<<8;}
  return v<=350?v:0;
 }
 static byte[] pack(long now,int p,int b,SecretKeySpec key,SecureRandom rng)throws Exception{
  byte[] body=ByteBuffer.allocate(11).putLong(now).put((byte)p).putShort((short)b).array();
  if(key==null)return body;
  byte[] nonce=new byte[12];rng.nextBytes(nonce);
  Cipher c=Cipher.getInstance("AES/GCM/NoPadding");
  c.init(Cipher.ENCRYPT_MODE,key,new GCMParameterSpec(128,nonce));
  return ByteBuffer.allocate(39).put(nonce).put(c.doFinal(body)).array();
 }
}
