package cl.lukas.pandalink;
import android.app.*;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.*;
import android.graphics.drawable.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.util.*;
import java.security.SecureRandom;
public class Main extends Activity {
 LinearLayout box,list; EditText ip; Switch wifi,j2; TextView status,key;
 Handler h=new Handler(Looper.getMainLooper());
 Set<String> seen=new HashSet<>();
 BluetoothLeScanner scanner;
 int mint=0xff58edd1,white=0xfff4f6ff;
 int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
 void style(View v,int bg){
  GradientDrawable d=new GradientDrawable();d.setColor(bg);d.setCornerRadius(dp(14));v.setBackground(d);
  v.setPadding(dp(16),dp(13),dp(16),dp(13));
  LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,-2);p.bottomMargin=dp(9);v.setLayoutParams(p);
 }
 TextView label(String s,int size,int color){
  TextView v=new TextView(this);v.setText(s);v.setTextSize(size);v.setTextColor(color);v.setPadding(0,dp(9),0,dp(12));box.addView(v);return v;
 }
 void button(LinearLayout parent,String s,int bg,View.OnClickListener fn){
  Button b=new Button(this);b.setText(s);b.setAllCaps(false);b.setTextColor(bg==mint?0xff101529:white);style(b,bg);b.setOnClickListener(fn);parent.addView(b);
 }
 Runnable tick=new Runnable(){public void run(){status.setText(Link.status());h.postDelayed(this,500);}};
 public void onCreate(Bundle b){
  super.onCreate(b);ScrollView scroll=new ScrollView(this);scroll.setBackgroundColor(0xff101529);
  box=new LinearLayout(this);box.setOrientation(1);box.setPadding(dp(22),dp(43),dp(22),dp(45));scroll.addView(box);setContentView(scroll);
  label("♥   PandaLink",28,white).setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
  status=label("",20,mint);style(status,0xff1c2940);
  button(box,"Detener transmisión",0xff813554,v->stopService(new Intent(this,Link.class)));
  j2=new Switch(this);j2.setText("Enviar como J2");box.addView(j2);
  wifi=new Switch(this);wifi.setText("Enviar a otro equipo por Wi-Fi");box.addView(wifi);
  ip=new EditText(this);ip.setHint("IPv4 del equipo que ejecuta GD");ip.setSingleLine();ip.setInputType(1);box.addView(ip);
  key=label("",17,mint);key.setTextIsSelectable(true);
  key.setText("Clave privada   "+Link.code);ip.setVisibility(8);key.setVisibility(8);
  wifi.setOnCheckedChangeListener((v,on)->{ip.setVisibility(on?0:8);key.setVisibility(on?0:8);});
  label("En este celular deja Wi-Fi desactivado y la clave del mod vacía. Para iniciar o cambiar destino, toca el sensor.",15,0xffbdcce1);
  button(box,"Buscar sensores Bluetooth",mint,v->search());
  list=new LinearLayout(this);list.setOrientation(1);box.addView(list);
  label("Si tu pulsera no aparece, activa su modo de transmisión de pulso o vincúlala desde Bluetooth. En Fit3 activa Medir continuamente.",14,0xffbdcce1);
  if(b==null)search();else h.postDelayed(()->{if(checkSelfPermission(Build.VERSION.SDK_INT>=31?"android.permission.BLUETOOTH_SCAN":"android.permission.ACCESS_FINE_LOCATION")==0)search();},300);
 }
 void say(String s){Toast.makeText(this,s,Toast.LENGTH_LONG).show();}
 public void onResume(){super.onResume();h.post(tick);}
 public void onPause(){h.removeCallbacks(tick);stopScan();super.onPause();}
 ScanCallback cb=new ScanCallback(){
  public void onScanResult(int type,ScanResult r){if(scanner!=null)add(r.getDevice(),false);}
  public void onScanFailed(int e){say("Error de búsqueda "+e+". Espera unos segundos.");}
 };
 void stopScan(){if(scanner!=null){try{scanner.stopScan(cb);}catch(Exception ignored){}scanner=null;}}
 void add(BluetoothDevice d,boolean paired){
  String a=d.getAddress();if(!seen.add(a))return;
  String name=d.getName();if(name==null)name="Sensor BLE";
  button(list,name+"  ·  "+a.substring(12)+(paired?"   Vinculado":""),0xff253451,v->{
   String host=wifi.isChecked()?ip.getText().toString().trim():"127.0.0.1";
   if(wifi.isChecked()&&!Link.privateIP(host)){say("Usa la IPv4 privada de tu PC o celular.");return;}
   stopScan();startForegroundService(new Intent(this,Link.class).putExtra("addr",a).putExtra("host",host).putExtra("p",j2.isChecked()?1:0));
  });
 }
 void search(){
  String[] perms=Build.VERSION.SDK_INT>=31?new String[]{"android.permission.BLUETOOTH_CONNECT","android.permission.BLUETOOTH_SCAN"}:new String[]{"android.permission.ACCESS_FINE_LOCATION"};
  for(String p:perms)if(checkSelfPermission(p)!=0){
   if(Build.VERSION.SDK_INT>=33)perms=new String[]{perms[0],perms[1],"android.permission.POST_NOTIFICATIONS"};
   requestPermissions(perms,1);return;
  }
  stopScan();list.removeAllViews();seen.clear();
  BluetoothAdapter a=getSystemService(BluetoothManager.class).getAdapter();
  if(a==null||!a.isEnabled()){say("Activa Bluetooth y vuelve a buscar.");return;}
  for(BluetoothDevice d:a.getBondedDevices())add(d,true);
  scanner=a.getBluetoothLeScanner();if(scanner!=null){scanner.startScan(cb);h.removeCallbacks(end);h.postDelayed(end,15000);}
 }
 Runnable end=()->stopScan();
 public void onRequestPermissionsResult(int r,String[] p,int[] results){
  if(results.length>0&&results[0]==0&&(Build.VERSION.SDK_INT<31||results.length>1&&results[1]==0))search();else say("Se necesita permiso para buscar sensores.");
 }
}
