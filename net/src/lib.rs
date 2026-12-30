mod local;
// No token is serialized, logged, or shared with the other player's worker.
use std::{ffi::{c_char,CStr},sync::{Mutex,OnceLock},thread,time::{Duration,Instant},net::{TcpStream,ToSocketAddrs},io::ErrorKind};
use serde_json::Value;
use tungstenite::{client_tls,Message,Error};
const SEC:Duration=Duration::from_secs(1);
#[derive(Default)]
struct Slot{ epoch:u64, status:i32, consent:String, bpm:i32, peak:i32, last:Option<Instant> }
impl Slot {
 fn fresh(&self)->i32 {if self.last.is_some_and(|t|t.elapsed()<10*SEC){self.bpm}else{0}}
 fn sample(&mut self,b:i32){self.bpm=b;self.last=Some(Instant::now());self.peak=self.peak.max(b);self.status=4;}
}
fn slot(i:usize)->std::sync::MutexGuard<'static,Slot>{
 static S:OnceLock<[Mutex<Slot>;2]>=OnceLock::new();
 S.get_or_init(Default::default)[i.min(1)].lock().unwrap_or_else(|e|e.into_inner())
}
#[derive(Clone, Copy)]
struct Job(usize,u64);
impl Job {
 fn live(self)->bool{slot(self.0).epoch==self.1}
 fn set(self,status:i32,url:&str)->bool{
  let mut s=slot(self.0);if s.epoch!=self.1{return false}
  s.status=status;s.consent=url.into();if status!=4{s.last=None;}true
 }
 fn wait(self,n:u64)->bool{for _ in 0..n*4{if !self.live(){return false}thread::sleep(Duration::from_millis(250));}self.live()}
 fn login(self,id:&str)->Option<String>{
  let http=ureq::AgentBuilder::new().redirects(0).timeout(12*SEC).build();
  let auth:Value=http.post("https://pulsoid.net/oauth2/device_authorization")
   .send_form(&[("client_id",id),("scope","data:heart_rate:read")]).ok()?.into_json().ok()?;
  let code=auth["device_code"].as_str()?;
  let url=auth["verification_uri_complete"].as_str()?;
  if !url.starts_with("https://pulsoid.net/")||url.len()>500||!self.set(2,url){return None}
  let mut interval=auth["interval"].as_u64().unwrap_or(5).clamp(1,60);
  let ttl=auth["expires_in"].as_u64().unwrap_or(600).min(3600);
  let start=Instant::now();
  while self.wait(interval) && start.elapsed().as_secs()<ttl {
   let reply=http.post("https://pulsoid.net/oauth2/token").send_form(&[
    ("client_id",id),("grant_type","urn:ietf:params:oauth:grant-type:device_code"),("device_code",code)]);
   match reply {
    Ok(r)=>{let j:Value=r.into_json().ok()?;return Some(j["access_token"].as_str()?.to_owned())},
    Err(ureq::Error::Status(_,r))=>{let v:Value=r.into_json().ok()?;match v["error"].as_str()?{
      "authorization_pending"=>continue,"slow_down"=>interval=(interval+5).min(60),_=>return None}},
    Err(_)=>continue
   }
  } None
 }
 fn stream(self,token:&str)->Result<(),bool>{
  let host="dev.pulsoid.net";
  let addr=(host,443).to_socket_addrs().map_err(|_|false)?;
  let tcp=addr.take(6).find_map(|a|if self.live(){TcpStream::connect_timeout(&a,5*SEC).ok()}else{None}).ok_or(false)?;
  tcp.set_read_timeout(Some(10*SEC)).map_err(|_|false)?;
  tcp.set_write_timeout(Some(10*SEC)).map_err(|_|false)?;
  let url=format!("wss://{host}/api/v1/data/real_time?access_token={token}");
  let (mut ws,_)=match client_tls(url.as_str(),tcp){
   Ok(pair)=>pair,Err(tungstenite::HandshakeError::Failure(Error::Http(r)))=>return Err(matches!(r.status().as_u16(),401|403)),Err(_)=>return Err(false)
  };
  if !self.set(3,""){return Ok(())}
  if let tungstenite::stream::MaybeTlsStream::Rustls(s)=ws.get_mut(){let _=s.sock.set_read_timeout(Some(SEC));}
  ws.set_config(|c|{c.max_message_size=Some(65536);c.max_frame_size=Some(65536);});
  let mut ping=Instant::now();let mut activity=Instant::now();
  while self.live(){
   if ping.elapsed()>18*SEC{ws.send(Message::Ping(vec![1].into())).map_err(|_|false)?;ping=Instant::now();}
   if activity.elapsed()>55*SEC{return Err(false)}
   let m=match ws.read(){Ok(m)=>m,Err(Error::Io(e)) if matches!(e.kind(),ErrorKind::WouldBlock|ErrorKind::TimedOut)=>continue,_=>return Err(false)};
   activity=Instant::now();
   match m{
    Message::Text(t)=>if let Some(b)=parse(t.as_str()){
     let mut s=slot(self.0);if s.epoch!=self.1{break} s.sample(b);
    },
    Message::Close(c)=>return Err(c.is_some_and(|f|matches!(u16::from(f.code),1008|4001|4003|4401|4403))),
    Message::Ping(_)=>{let _=ws.flush();},_=>()
   }
  }
  let _=ws.close(None);Ok(())
 }
 fn run(self,key:String,manual:bool){
  let token=if manual{key}else if let Some(t)=self.login(&key){t}else{self.set(6,"");return};
  if !valid(&token){self.set(6,"");return}
  let mut delay=1;
  if !self.set(3,""){return}
  while self.live(){
   let connected=Instant::now();
   match self.stream(&token){Ok(())=>return,Err(true)=>{self.set(6,"");return},Err(false)=>{}}
   if connected.elapsed()>30*SEC{delay=1;}
   if !self.set(5,"")|| !self.wait(delay){return}delay=(delay*2).min(30);
  }
 }
}
fn valid(s:&str)->bool{(8..=512).contains(&s.len())&&s.bytes().all(|b|b.is_ascii_alphanumeric()||b"-._~".contains(&b))}
fn parse(t:&str)->Option<i32>{
 let v:Value=serde_json::from_str(t).ok()?;
 let b=v["data"]["heart_rate"].as_i64()?;
 (1..=350).contains(&b).then_some(b as i32)
}
#[no_mangle]pub extern "C" fn pp_end(i:usize){
 let mut s=slot(i); *s=Slot{epoch:s.epoch.wrapping_add(1),..Default::default()};
}
#[no_mangle]pub unsafe extern "C" fn pp_begin(i:usize,k:*const c_char,manual:i32){
 if i>1||k.is_null(){return}
 let key=CStr::from_ptr(k).to_string_lossy().trim().to_owned();
 pp_end(i);let j=Job(i,slot(i).epoch);
 if manual==2 {j.set(1,"");if thread::Builder::new().spawn(move||local::listen(j,key)).is_err(){j.set(7,"");}return}
 if !valid(&key){j.set(6,"");return}j.set(1,"");
 if thread::Builder::new().spawn(move||j.run(key,manual!=0)).is_err(){j.set(6,"");}
}
#[no_mangle]pub extern "C" fn pp_status(i:usize)->i32{let s=slot(i);if s.status==4&&s.fresh()==0{3}else{s.status}}
#[no_mangle]pub extern "C" fn pp_bpm(i:usize)->i32{slot(i).fresh()}
#[no_mangle]pub extern "C" fn pp_peak(i:usize,reset:i32)->i32{let mut s=slot(i);let peak=s.peak;if reset!=0{s.peak=0}peak}
#[no_mangle]pub unsafe extern "C" fn pp_url(i:usize,buf:*mut u8,len:usize){
 let s=slot(i);if len>s.consent.len()&&!buf.is_null(){std::ptr::copy_nonoverlapping(s.consent.as_ptr(),buf,s.consent.len());*buf.add(s.consent.len())=0;}
}
#[no_mangle]pub unsafe extern "C" fn pp_qr(i:usize,buf:*mut u8,len:usize)->usize{
 let url=slot(i).consent.clone();if url.is_empty()||buf.is_null(){return 0}
 let Ok(q)=qrcode::QrCode::new(url.as_bytes()) else{return 0};
 let n=q.width()+8;if len<n*n*4{return 0}
 let pixels=std::slice::from_raw_parts_mut(buf,n*n*4);pixels.fill(255);
 for y in 4..n-4{for x in 4..n-4{if q[(x-4,y-4)]==qrcode::Color::Dark{let a=(y*n+x)*4;pixels[a..a+3].fill(0)}}} n
}
#[cfg(test)]mod tests{
 use super::*;
 #[test]fn messages(){
 assert_eq!(parse(r#"{"measured_at":1234,"data":{"heart_rate":167}}"#),Some(167));
 for v in ["{}","null","bad",r#"{"data":{"heart_rate":0}}"#]{assert_eq!(parse(v),None)}
 assert!(!valid("abcd?efg&token"));assert!(valid("01234567-89abcdef"));
 }
 #[test]fn isolation(){
 pp_end(0);pp_end(1);let j=Job(1,slot(1).epoch);
 slot(0).sample(168);slot(1).sample(135);slot(0).sample(140);
 assert_eq!(pp_peak(0,1),168);assert_eq!(pp_peak(0,0),0);assert_eq!(pp_peak(1,0),135);
 assert_eq!(pp_bpm(0),140);pp_end(1);assert!(!j.live());assert_eq!(pp_bpm(1),0);
 slot(0).last=Some(Instant::now()-12*SEC);assert_eq!(pp_bpm(0),0);
 }
}
