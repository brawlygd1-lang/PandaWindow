use super::*;
use ring::{aead::*,digest};
use std::{net::UdpSocket,time::{SystemTime,UNIX_EPOCH}};
fn key(code:&str)->LessSafeKey {
 let d=digest::digest(&digest::SHA256,code.as_bytes());
 LessSafeKey::new(UnboundKey::new(&AES_256_GCM,d.as_ref()).unwrap())
}
fn decode(packet:&mut [u8], secret:Option<&LessSafeKey>, player:u8,now:u64,last:u64)->Option<(u64,i32)> {
 let data=match secret {
  Some(k) if packet.len()==39=>{
   let (n,body)=packet.split_at_mut(12);
   k.open_in_place(Nonce::try_assume_unique_for_key(n).ok()?,Aad::empty(),body).ok()?
  },
  None if packet.len()==11=>packet,
  _=>return None
 };
 let ts=u64::from_be_bytes(data[..8].try_into().ok()?);
 let bpm=u16::from_be_bytes([data[9],data[10]]) as i32;
 (data[8]==player && ts>last && now.abs_diff(ts)<30000 && (1..=350).contains(&bpm)).then_some((ts,bpm))
}
pub(super) fn listen(j:Job,code:String){
 let secret=if code.is_empty(){None}else{Some(key(&code))};
 let addr=if secret.is_some(){"0.0.0.0"}else{"127.0.0.1"};
 let mut tries=0;
 let socket=loop{
  if !j.live(){return}
  match UdpSocket::bind((addr,39170+j.0 as u16)){
   Ok(s)=>break s,
   Err(_) if tries<8=>{tries+=1;thread::sleep(Duration::from_millis(100))},
   Err(_)=>{j.set(7,"");return}
  }
 };
 if socket.set_read_timeout(Some(Duration::from_millis(300))).is_err(){j.set(7,"");return}
 if !j.set(3,""){return}
 let mut last=0;
 let mut buf=[0;2048];
 while j.live(){
  let Ok((len,_))=socket.recv_from(&mut buf) else{continue};
  let now=SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_millis() as u64;
  if let Some((ts,b))=decode(&mut buf[..len],secret.as_ref(),j.0 as u8,now,last){
   let mut s=slot(j.0);if s.epoch!=j.1{return} s.sample(b);last=ts;
  }
 }
}
#[test]fn packets(){
 let mut b=[0,0,0,0,0,0,0,1,1,0,171];
 assert_eq!(decode(&mut b,None,1,2,0),Some((1,171)));
 assert_eq!(decode(&mut b,None,0,2,0),None);
 assert_eq!(decode(&mut b,None,1,2,1),None);
 assert_eq!(decode(&mut b,None,1,40000,0),None);
 let mut encrypted=[0,1,2,3,4,5,6,7,8,9,10,11,59,101,225,211,6,73,227,104,124,20,161,191,174,99,213,32,51,4,99,44,55,50,199,110,84,21,194];
 assert_eq!(decode(&mut encrypted.clone(),Some(&key("wrong")),1,2,0),None);
 assert_eq!(decode(&mut encrypted,Some(&key("abcdefghijklmnopqrst")),1,2,0),Some((1,171)));
}
