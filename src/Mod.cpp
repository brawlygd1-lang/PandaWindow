#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/loader/Setting.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <cmath>
#include <memory>
#include "Core.hpp"

using namespace geode::prelude;
extern "C" {
 void pp_begin(size_t,char const*,int);
 void pp_end(size_t);
 int pp_status(size_t);
 int pp_bpm(size_t);
 int pp_peak(size_t,int);
 void pp_url(size_t,unsigned char*,size_t);
 size_t pp_qr(size_t,unsigned char*,size_t);
}
namespace {
using pulse::Entry;
constexpr unsigned pink=0xFF476A,ice=0x4BE7D7,muted=0xB9C9E3,ink=0x11162D,panel=0x222C49;
bool flag(char const* name){return Mod::get()->getSettingValue<bool>(name);}
float value(char const* name){return static_cast<float>(Mod::get()->getSettingValue<double>(name));}
ccColor3B rgb(unsigned c){return {GLubyte(c>>16),GLubyte(c>>8),GLubyte(c)};}
ccColor4F rgba(unsigned c,float a=1.f){auto v=rgb(c);return {v.r/255.f,v.g/255.f,v.b/255.f,a};}
void plate(CCNode* p,float x,float y,float w,float h,unsigned c,float r=7,float a=1){
 auto d=CCDrawNode::create();CCPoint v[24];r=std::min({r,w*.48f,h*.48f});
 for(int j=0;j<4;j++)for(int k=0;k<6;k++){
  float theta=(j+k*.2f)*1.57079633f;
  v[j*6+k]=CCPoint{x+((j==0||j==3)?1.f:-1.f)*(w/2-r)+r*std::cos(theta),
            y+(j<2?1.f:-1.f)*(h/2-r)+r*std::sin(theta)};
 }
 d->drawPolygon(v,24,rgba(c,a),0,rgba(c,0));p->addChild(d,-1);
}
CCLabelBMFont* txt(CCNode* p,std::string const& str,float x,float y,float scale,unsigned c=0xffffff,float maxW=500,bool useChatFont=false){
 auto l=CCLabelBMFont::create(str.c_str(),useChatFont?"chatFont.fnt":"bigFont.fnt");
 l->setColor(rgb(c));l->setPosition({x,y});
 l->setScale(std::min(scale,maxW/std::max(1.f,l->getContentSize().width)));p->addChild(l,2);return l;
}
CCNode* heart(CCNode* p,float x,float y){
 auto d=CCDrawNode::create();auto c=rgba(pink);
 d->drawDot({-3.55f,2.4f},4.55f,c);d->drawDot({3.55f,2.4f},4.55f,c);
 CCPoint v[]={{-7.65f,.5f},{0,-7.7f},{7.65f,.5f},{4,3.3f},{-4,3.3f}};
 d->drawPolygon(v,5,c,0,c);d->drawSegment({-5.6f,3.4f},{-4.2f,4.65f},.72f,rgba(0xffc8d7));
 d->setPosition({x,y});p->addChild(d,3);return d;
}
Button* chip(CCNode* p,std::string name,float x,float y,float w,unsigned bg,Button::ButtonCallback cb){
 auto face=CCNode::create();face->setContentSize({w,26});face->setAnchorPoint({.5,.5});
 plate(face,w/2,13,w,26,bg,7);txt(face,name,w/2,13,.37f,bg==ice?ink:0xffffff,w-10);
 auto b=Button::createWithNode(face,std::move(cb));b->setPosition({x,y});p->addChild(b,5);return b;
}
std::string bpmText(int b){return b>0?std::to_string(b):"--";}
std::string historyKey(GJGameLevel* level){
 int id=level->m_levelID.value();std::string identity=std::to_string(id);
 if(id<=0){unsigned h=2166136261u;for(unsigned char c:level->m_levelName)h=(h^c)*16777619u;
  identity=std::to_string(level->m_levelIndex)+"-"+std::to_string(h);}
 return "progress-"+std::to_string(int(level->m_levelType))+"-"+identity;
}
std::string saved(std::string const& key){return Mod::get()->getSavedValue<std::string>(key,"");}
std::string date(long long t){
 std::time_t stamp=static_cast<std::time_t>(t);std::tm result{};
#ifdef GEODE_IS_WINDOWS
 localtime_s(&result,&stamp);
#else
 localtime_r(&stamp,&result);
#endif
 char buf[40]={};std::strftime(buf,sizeof(buf),"%d/%m/%Y %H:%M:%S",&result);return buf;
}
class Sheet:public Popup{
protected:
 bool base(std::string title){
  if(!Popup::init(362,256))return false;
  m_bgSprite->setVisible(false);plate(m_mainLayer,181,128,362,256,0x455275,15);
  plate(m_mainLayer,181,128,359,253,ink,14);
  heart(m_mainLayer,36,231);txt(m_mainLayer,title,181,231,.58f,0xffffff,255);
  return true;
 }
};
class Connect final:public Sheet{
 size_t player=0;bool manual=false,local=true;
 TextInput* field=nullptr;CCLabelBMFont* status=nullptr;
 CCNode* qr=nullptr;std::string lastUrl;
 CCLabelBMFont* bpm[2]{};CCLabelBMFont* mode=nullptr;
 Button* toggle=nullptr;Button* browse=nullptr;Button* start=nullptr;Button* signout=nullptr;Button* registerBtn=nullptr;
 void select(size_t i){
  player=i;field->setPasswordMode(local||manual);field->setString((local||manual)?"":saved("client-id"));
  field->setPlaceholder(local?"Mismo celular: dejar vacio":manual?"Token personal":"Client ID publico");
  mode->setString(local?"PANDALINK   /   CLAVE SOLO PARA WI-FI":manual?"TOKEN PERSONAL  /  SOLO ESTA SESION":"PULSOID BRO  /  CLIENT ID");
  lastUrl.clear();if(qr){qr->removeFromParent();qr=nullptr;}
  refresh(0);
 }
 void connect(){
  auto key=field->getString();if(local){
   if(!key.empty()&&key.size()!=20){FLAlertLayer::create("PandaLink","Usa los 20 caracteres de la clave Wi-Fi o deja el campo vacio para este celular.","OK")->show();return;}
   if(player==1)Mod::get()->setSettingValue<bool>("two",true);
   pp_begin(player,key.c_str(),2);field->setString("");refresh(0);return;
  }
  if(key.size()<8){status->setString(manual?"Falta el token":"Falta el Client ID");return;}
  if(!manual)Mod::get()->setSavedValue("client-id",key);
  if(player==1)Mod::get()->setSettingValue<bool>("two",true);
  pp_begin(player,key.c_str(),manual);if(manual)field->setString("");refresh(0);
 }
 void refresh(float){
  const char* states[]={"Sin conectar","Conectando...","Autoriza desde tu celular","Esperando sensor","En vivo","Reconectando...","Revisa acceso o ID","Puerto ocupado"};
  int s=pp_status(player);
  for(size_t i=0;i<2;i++){
   auto n=pp_bpm(i);
   auto line=std::string(i==player?"> ":"")+"J"+std::to_string(i+1)+"   "+bpmText(n)+" BPM";
   bpm[i]->setString(line.c_str());bpm[i]->setColor(rgb(i==player?ice:muted));
  }
  auto line=std::string(player?"J2   /   ":"J1   /   ")+states[std::clamp(s,0,7)];
  status->setString(line.c_str());status->setColor(rgb(s>=6?pink:ice));
  unsigned char url[520]={};pp_url(player,url,sizeof(url));std::string link(reinterpret_cast<char*>(url));
  bool pending=!link.empty();
  if(link!=lastUrl){
   lastUrl=link;if(qr){qr->removeFromParent();qr=nullptr;}
   if(pending){
    std::vector<unsigned char> pixels(192*192*4);
    auto n=pp_qr(player,pixels.data(),pixels.size());
    if(n){
     auto tex=new CCTexture2D();
     if(tex->initWithData(pixels.data(),kCCTexture2DPixelFormat_RGBA8888,n,n,{float(n),float(n)})){
      tex->setAliasTexParameters();auto sprite=CCSprite::createWithTexture(tex);
      sprite->setPosition({266,105});sprite->setScale(111.f/sprite->getContentSize().width);
      m_mainLayer->addChild(sprite,8);qr=sprite;
     }
     tex->release();
    }
   }
  }
  toggle->setVisible(!pending);browse->setVisible(pending);field->setVisible(!pending);mode->setVisible(!pending);
  registerBtn->setVisible(!pending&&!local&&!manual);start->setVisible(!pending);
  signout->setPosition({pending?92.f:254.f,pending?70.f:86.f});
 }
 bool setup(){
  if(!base("PandaPulse"))return false;
  for(size_t i=0;i<2;i++){
   float x=99.f+i*164.f;
   auto face=CCNode::create();face->setContentSize({156,32});face->setAnchorPoint({.5,.5});
   plate(face,78,16,156,32,panel,9);bpm[i]=txt(face,"J1   -- BPM",78,16,.44f,ice,145);
   auto b=Button::createWithNode(face,[this,i](Button*){select(i);});
   b->setPosition({x,197});m_mainLayer->addChild(b,5);
  }
  status=txt(m_mainLayer,"J1 / Sin conectar",181,168,.36f,ice);
  mode=txt(m_mainLayer,"PULSOID BRO  /  CLIENT ID",181,148,.42f,muted,316,true);
  field=TextInput::create(310,"Client ID publico","chatFont.fnt");field->setMaxCharCount(512);
  field->setFilter("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~");
  field->setPosition({181,124});m_mainLayer->addChild(field,4);
  start=chip(m_mainLayer,"Conectar",107,86,138,ice,[this](Button*){connect();});
  signout=chip(m_mainLayer,"Desconectar",254,86,138,0x773449,[this](Button*){pp_end(player);select(player);});
  browse=chip(m_mainLayer,"Abrir Pulsoid",92,110,143,ice,[this](Button*){if(!lastUrl.empty())web::openLinkInBrowser(lastUrl);});
  registerBtn=chip(m_mainLayer,"Crear Client ID",254,51,138,panel,[](Button*){web::openLinkInBrowser("https://pulsoid.net/ui/api-clients");});
  toggle=chip(m_mainLayer,"Cambiar modo",107,51,138,panel,[this](Button*){if(local)local=false;else if(!manual)manual=true;else{local=true;manual=false;}select(player);});
  txt(m_mainLayer,"PandaLink: inicia el sensor en la app Android. J2 comparte maximos.",181,18,.43f,muted,327,true);
  select(0);schedule(schedule_selector(Connect::refresh),.3f);return true;
 }
public:
 static void open(){auto p=new Connect;if(p->setup()){p->autorelease();p->show();}else delete p;}
};
class History final:public Sheet{
 std::string key;std::vector<Entry> rows;int page=0;CCNode* table=nullptr;
 void render(){
  if(table)table->removeFromParent();table=CCNode::create();m_mainLayer->addChild(table,1);
  int count=std::max(1,(int(rows.size())+4)/5);page=std::clamp(page,0,count-1);
  txt(table,"AVANCE",54,198,.32f,muted);txt(table,"FECHA Y HORA",161,198,.32f,muted);
  txt(table,"J1",262,198,.34f,ice);txt(table,"J2",311,198,.34f,ice);
  if(rows.empty()){
   txt(table,"Aun no hay records",181,136,.5f);
   txt(table,"Supera tu mejor porcentaje con el sensor conectado",181,110,.5f,muted,308,true);
  }
  for(int i=0;i<5&&page*5+i<int(rows.size());i++){
   auto r=rows[page*5+i];float y=174-i*26;
   plate(table,181,y,322,23,i%2?0x19223B:panel,5);
   txt(table,std::to_string(r.percent)+"%",54,y,.41f,0xffffff,56);
   txt(table,date(r.when),161,y,.53f,muted,144,true);
   txt(table,bpmText(r.a),262,y,.4f,pulse::color(r.a),42);
   txt(table,bpmText(r.b),311,y,.4f,pulse::color(r.b),42);
  }
  txt(table,std::to_string(page+1)+" / "+std::to_string(count),181,47,.32f,muted);
 }
 bool setup(GJGameLevel* level){
  if(!base("Maximos del nivel"))return false;
  key=historyKey(level);rows=pulse::decode(saved(key));
  chip(m_mainLayer,"<",43,28,44,panel,[this](Button*){--page;render();});
  chip(m_mainLayer,">",319,28,44,panel,[this](Button*){++page;render();});
  chip(m_mainLayer,"Sensores",119,22,88,ice,[](Button*){Connect::open();});
  chip(m_mainLayer,"Borrar",243,22,88,panel,[this](Button*){
    geode::createQuickPopup("PandaPulse","Borrar los registros de este nivel?","Cancelar","Borrar",
      [self=Ref<History>(this)](FLAlertLayer*,bool yes){if(yes){Mod::get()->setSavedValue(self->key,std::string{});self->rows.clear();self->render();}});
  });
  render();return true;
 }
public:
 static void open(GJGameLevel* level){if(!level)return;auto p=new History;if(p->setup(level)){p->autorelease();p->show();}else delete p;}
};
class Monitor final:public CCNode{
 struct Row{CCNode* root=nullptr;CCNode* icon=nullptr;CCLabelBMFont* number=nullptr;CCLabelBMFont* who=nullptr;int seen=-1;float phase=0;};
 Row rows[2];bool sync=true,two=false;
 void update(float dt)override{
  for(size_t i=0;i<(two?2u:1u);i++){
   auto& r=rows[i];int b=r.seen;
   if(b<=0){r.icon->setScale(.87f);continue;}
   r.phase=std::fmod(r.phase+std::min(dt,.1f)*(sync?float(b):75.f)/60.f,1.f);
   float t=r.phase;
   auto peak=[](float t,float w){return std::max(0.f,1.f-std::abs(t)/w);};
   r.icon->setScale(.91f+.23f*peak(t-.12f,.11f)+.12f*peak(t-.34f,.11f));
  }
 }
 void poll(float){
  if(!flag("enabled")){setVisible(false);return;}
  two=flag("two");sync=flag("sync");
  bool active=pp_status(0)!=0||(two&&pp_status(1)!=0);
  setVisible(active);if(!active)return;
  auto win=CCDirector::sharedDirector()->getWinSize();
  float s=value("size");float width=99*s,height=(two?59:28)*s;
  float right=win.width-37,top=win.height-8;
  float x=8+std::max(0.f,right-width-8)*value("x");
  float y=8+height+std::max(0.f,top-height-8)*value("y");
  setPosition({x,y});setScale(s);
  rows[1].root->setVisible(two);
  for(size_t i=0;i<(two?2u:1u);++i){
   auto& r=rows[i];int b=pp_bpm(i);
   r.who->setVisible(two);r.icon->setPositionX(two?31:18);r.number->setPositionX(two?64:51);
   if(b!=r.seen){
    r.seen=b;r.number->setString(bpmText(b).c_str());
    r.number->setColor(rgb(b?pulse::color(b):muted));
   }
  }
 }
public:
 static Monitor* make(){
  auto m=new Monitor;if(!m->init()){delete m;return nullptr;}m->autorelease();
  for(size_t i=0;i<2;i++){
   auto& r=m->rows[i];r.root=CCNode::create();r.root->setPosition({0.f,-float(i)*31-14});m->addChild(r.root);
   plate(r.root,49.5f,0,99,28,ink,10,.84f);
   r.icon=heart(r.root,18,0);r.who=txt(r.root,i?"J2":"J1",12,0,.28f,ice,16);
   r.number=txt(r.root,"---",51,0,.54f,0xffffff,42);
   txt(r.root,"BPM",89,0,.31f,muted,17,true);
  }
  m->poll(0);m->schedule(schedule_selector(Monitor::poll),.125f);m->scheduleUpdate();return m;
 }
};
struct Tracker{
 pulse::Attempt attempt;std::string key;bool active=false,eligible=false,duo=false;
 void begin(PlayLayer* p,GJGameLevel* level){
  if(!level)return;
  active=true;key=historyKey(level);duo=flag("two");
  eligible=flag("save")&&!p->m_isPracticeMode&&!p->m_isTestMode&&!p->m_startPosObject;
  attempt.begin(level->m_normalPercent.value());
  for(size_t i=0;i<2;i++)pp_peak(i,1);
 }
 void mark(PlayLayer* p,int pct){
  if(!active||!eligible||p->m_isPracticeMode||p->m_isTestMode||p->m_startPosObject)return;
  attempt.end(pct,std::time(nullptr));
 }
 void finish(){
  if(!active)return;active=false;
  int a=pp_peak(0,1),b=pp_peak(1,1);
  if(!eligible||!flag("save")||!attempt.finish(a,duo?b:0))return;
  auto old=saved(key);auto rows=pulse::decode(old);
  if(!rows.empty()&&rows.front().percent>=attempt.e.percent)return;
  Mod::get()->setSavedValue(key,pulse::encode(attempt.e)+old);
 }
};
void addHistory(CCNode* node,GJGameLevel* level,float x,float y){
 auto b=chip(node,"Pulso",x,y,65,0x85284B,[level](Button*){History::open(level);});
 b->setID("level-pulse"_spr);b->setZOrder(99);
}
}
class $modify(PandaPulsePlay,PlayLayer){
 struct Fields{Tracker tracker;};
 bool init(GJGameLevel* level,bool noObjects){
  if(!PlayLayer::init(level,noObjects))return false;
  if(auto m=Monitor::make()){m->setID("pulse-hud"_spr);addChild(m,97);}
  if(!m_fields->tracker.active)m_fields->tracker.begin(this,level);return true;
 }
 void destroyPlayer(PlayerObject* player,GameObject* obj){
  int pct=std::clamp(getCurrentPercentInt(),0,99);
  PlayLayer::destroyPlayer(player,obj);
  if((m_player1&&m_player1->m_isDead)||(m_player2&&m_player2->m_isDead))
   m_fields->tracker.mark(this,pct);
 }
 void levelComplete(){
  m_fields->tracker.mark(this,100);PlayLayer::levelComplete();
 }
 void resetLevel(){
  m_fields->tracker.finish();PlayLayer::resetLevel();m_fields->tracker.begin(this,m_level);
 }
 void onQuit(){m_fields->tracker.finish();PlayLayer::onQuit();}
 void onExit(){if(m_hasCompletedLevel)m_fields->tracker.finish();PlayLayer::onExit();}
};
class $modify(PandaPulseInfo,LevelInfoLayer){
 bool init(GJGameLevel* level,bool challenge){
  if(!LevelInfoLayer::init(level,challenge))return false;
  addHistory(this,level,91,23);return true;
 }
};
class $modify(PandaPulseEdit,EditLevelLayer){
 bool init(GJGameLevel* level){
  if(!EditLevelLayer::init(level))return false;
  addHistory(this,level,91,23);return true;
 }
};
class $modify(PandaPulsePage,LevelPage){
 bool init(GJGameLevel* level){
  if(!LevelPage::init(level))return false;
  if(level)addHistory(this,level,CCDirector::sharedDirector()->getWinSize().width*.5f,46);return true;
 }
};
class $modify(PandaPulsePause,PauseLayer){
 void customSetup(){
  PauseLayer::customSetup();
  auto size=CCDirector::sharedDirector()->getWinSize();
  chip(this,"Sensores",size.width-65,49,78,0x85284B,[](Button*){Connect::open();});
 }
};
$execute{
 ButtonSettingPressedEventV3(Mod::get(),"accounts").listen([](std::string_view){Connect::open();}).leak();
 listenForSettingChanges<bool>("two",[](bool on){if(!on)pp_end(1);});
}
