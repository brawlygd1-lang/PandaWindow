package cl.lukas.pandalink;
import android.app.*;
import android.bluetooth.*;
import android.content.*;
import android.os.*;
import java.util.UUID;
import java.net.*;
import java.nio.ByteBuffer;
import java.security.*;
import javax.crypto.*;
import javax.crypto.spec.*;
public class Link extends Service {
 static final SecureRandom rng=new SecureRandom();
 static String generate(){
  StringBuilder b=new StringBuilder();String alphabet="abcdefghijkmnpqrstuvwxyz23456789";
  for(int i=0;i<20;i++)b.append(alphabet.charAt(rng.nextInt(alphabet.length())));return b.toString();
 }
 static final String code=generate();
 static volatile String state="Sin conexión";
 static volatile long last;
 static String status(){return last>0&&SystemClock.elapsedRealtime()-last>=10000?"Sin datos recientes":state;}
 static boolean privateIP(String ip){
  if(!ip.matches("[0-9]{1,3}([.][0-9]{1,3}){3}"))return false;
  try{return InetAddress.getByName(ip).isSiteLocalAddress();}catch(Exception e){return false;}
 }
 static UUID id(String v){return UUID.fromString("0000"+v+"-0000-1000-8000-00805f9b34fb");}
 HandlerThread worker=new HandlerThread("PandaLink");Handler h;
 BluetoothGatt g;BluetoothDevice device;InetAddress dest;int player;DatagramSocket socket;
 boolean local;SecretKeySpec key;
 public IBinder onBind(Intent i){return null;}
 public void onCreate(){
  super.onCreate();worker.start();h=new Handler(worker.getLooper());
  getSystemService(NotificationManager.class).createNotificationChannel(new NotificationChannel("pulse","Sensor",NotificationManager.IMPORTANCE_LOW));
 }
 public int onStartCommand(Intent i,int flags,int start){
  if(i==null||"stop".equals(i.getAction())){stopSelf();return START_NOT_STICKY;}
  PendingIntent stop=PendingIntent.getService(this,0,new Intent(this,Link.class).setAction("stop"),PendingIntent.FLAG_IMMUTABLE);
  startForeground(1,new Notification.Builder(this,"pulse").setSmallIcon(android.R.drawable.ic_menu_share)
   .setContentTitle("PandaLink").setContentText("Sensor de pulso activo").setOngoing(true)
   .setContentIntent(PendingIntent.getActivity(this,1,new Intent(this,Main.class),PendingIntent.FLAG_IMMUTABLE))
   .addAction(new Notification.Action.Builder(android.R.drawable.ic_delete,"Detener",stop).build()).build());
  h.post(()->{
   close();if(socket!=null)socket.close();
   try{
    player=i.getIntExtra("p",0);String host=i.getStringExtra("host");local="127.0.0.1".equals(host);
    if(!local&&!privateIP(host))throw new IllegalArgumentException();
    dest=InetAddress.getByName(host);socket=new DatagramSocket();
    key=new SecretKeySpec(MessageDigest.getInstance("SHA-256").digest(code.getBytes("UTF-8")),"AES");
    device=getSystemService(BluetoothManager.class).getAdapter().getRemoteDevice(i.getStringExtra("addr"));connect();
   }catch(Exception e){set("Revisa Bluetooth y destino");}
  });return START_NOT_STICKY;
 }
 void set(String s){last=0;state=s;}
 void close(){h.removeCallbacks(retry);h.removeCallbacks(timeout);if(g!=null){try{g.close();}catch(Exception ignored){}g=null;}}
 Runnable retry=()->connect();
 Runnable timeout=()->again();
 void again(){close();set("Reconectando…");h.postDelayed(retry,4000);}
 void connect(){
  set("Conectando…");
  try{g=device.connectGatt(this,false,cb,BluetoothDevice.TRANSPORT_LE,BluetoothDevice.PHY_LE_1M_MASK,h);h.postDelayed(timeout,18000);}
  catch(Exception e){set("Revisa permisos y Bluetooth");}
 }
 BluetoothGattCallback cb=new BluetoothGattCallback(){
  public void onConnectionStateChange(BluetoothGatt a,int s,int next){
   if(a!=g)return;
   if(s!=0||next==0){again();return;}
   if(next==2&&!a.discoverServices())again();
  }
  public void onServicesDiscovered(BluetoothGatt a,int s){
   if(a!=g)return;if(s!=0){again();return;}
   BluetoothGattService hr=a.getService(id("180d"));
   BluetoothGattCharacteristic c=hr==null?null:hr.getCharacteristic(id("2a37"));
   BluetoothGattDescriptor d=c==null?null:c.getDescriptor(id("2902"));
   if(d==null){close();set("Sin perfil de pulso BLE");return;}
   d.setValue((c.getProperties()&16)!=0?BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE:BluetoothGattDescriptor.ENABLE_INDICATION_VALUE);
   if(!a.setCharacteristicNotification(c,true)||!a.writeDescriptor(d))again();
  }
  public void onDescriptorWrite(BluetoothGatt a,BluetoothGattDescriptor d,int s){
   if(a!=g)return;if(s!=0){again();return;}h.removeCallbacks(timeout);set("Esperando pulso de la banda…");
  }
  public void onCharacteristicChanged(BluetoothGatt a,BluetoothGattCharacteristic c){receive(a,c.getValue());}
  public void onCharacteristicChanged(BluetoothGatt a,BluetoothGattCharacteristic c,byte[] data){receive(a,data);}
 };
 void receive(BluetoothGatt a,byte[] data){
  if(a!=g)return;
  int bpm=Packet.bpm(data);if(bpm==0){set("Ajusta la banda en tu muñeca");return;}
  try{
   byte[] bytes=Packet.pack(System.currentTimeMillis(),player,bpm,local?null:key,rng);
   socket.send(new DatagramPacket(bytes,bytes.length,dest,39170+player));
   state=bpm+" BPM   ·   J"+(player+1)+(local?"   Local":"   Wi-Fi");last=SystemClock.elapsedRealtime();
  }catch(Exception e){set("No se pudo enviar el pulso");}
 }
 public void onDestroy(){
  h.post(()->{close();if(socket!=null)socket.close();set("Sin conexión");worker.quit();});super.onDestroy();
 }
}
