#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Button.hpp>
#include <array>
#include <chrono>
#include <functional>
#include <limits>
#include "Layout.hpp"

using namespace geode::prelude;
namespace {
using namespace pt;
using Clock=std::chrono::steady_clock;
constexpr size_t none=std::numeric_limits<size_t>::max();
Point screenSize(){auto s=CCDirector::sharedDirector()->getWinSize();return {s.width,s.height};}
CCPoint cc(Point p){return {p.x,p.y};}
ccColor3B tint(uint32_t rgb){return {GLubyte(rgb>>16),GLubyte(rgb>>8),GLubyte(rgb)};}
auto savePath(){return Mod::get()->getSaveDir()/"text-layout.pt";}
pt::Layout& library(){
    static pt::Layout saved=[]{
        auto data=file::readString(savePath());
        if(data.isOk())if(auto l=decode(data.unwrap()))return std::move(*l);
        return pt::Layout{};
    }();
    return saved;
}
bool save(pt::Layout const& layout){
    pt::Layout next=layout;
    if(file::writeStringSafe(savePath(),encode(next)).isErr())return false;
    library()=std::move(next);return true;
}

// Static game overlay. It has no scheduled update and no input delegate.
class Canvas final:public CCNode{
    std::vector<Label*> labels;
    float lineHeight=30.f;
public:
    static Canvas* make(){
        auto* node=new Canvas;
        if(!node->init()){delete node;return nullptr;}
        auto* metric=Label::create("Ag","chatFont.fnt");
        if(metric)node->lineHeight=std::max(1.f,metric->getContentSize().height);
        node->autorelease();return node;
    }
    Box bounds(size_t i,Item const& item)const{
        auto dim=labels.at(i)->getContentSize();
        return box(item,screenSize(),{std::max(1.f,dim.width),std::max(1.f,dim.height)},lineHeight);
    }
    void apply(size_t i,Item const& item){
        auto* l=labels.at(i);
        auto screen=screenSize();
        l->setPosition({item.x*screen.x,item.y*screen.y});
        l->setScale(screen.y*item.size/lineHeight);
        l->setColor(tint(item.rgb));
    }
    void append(Item const& item){
        auto* l=Label::create(item.value,"chatFont.fnt");
        l->setAnchorPoint({.5f,.5f});
        l->setAlignment(Label::Alignment::Center);
        l->setMaxWidth(lineHeight*25.f);
        l->setBreakWords(true);
        addChild(l);labels.push_back(l);
        apply(labels.size()-1,item);
    }
    void change(size_t i,Item const& item){
        labels.at(i)->setText(item.value);apply(i,item);
    }
    void removeItem(size_t i){
        labels.at(i)->removeFromParentAndCleanup(true);labels.erase(labels.begin()+i);
    }
    void showItems(pt::Layout const& layout){
        removeAllChildrenWithCleanup(true);labels.clear();
        labels.reserve(layout.items.size());
        for(auto const& item:layout.items)append(item);
    }
};
Canvas* canvasFor(PlayLayer* play){
    if(!play)return nullptr;
    return static_cast<Canvas*>(play->getChildByID("text-overlay"_spr));
}

struct TextValue {std::string text;uint32_t color;};
class TextDialog final:public Popup{
    TextInput* input=nullptr;
    TextInput* hex=nullptr;
    CCLabelBMFont* message=nullptr;
    Label* sample=nullptr;
    std::function<void(std::optional<TextValue>)> callback;
    bool done=false;
    void colorChanged(){
        if(auto c=parseColor(hex->getString()))sample->setColor(tint(*c));
    }
    void complete(){
        auto color=parseColor(hex->getString());
        auto value=input->getString();
        if(!validText(value)){message->setString("Escribe un texto (hasta 240 caracteres).");return;}
        if(!color){message->setString("Usa seis digitos hex, por ejemplo FF5080.");return;}
        input->unfocus();hex->unfocus();done=true;
        if(callback)callback(TextValue{std::move(value),*color});
        Popup::onClose(nullptr);
    }
public:
    static TextDialog* make(Item const& initial,std::function<void(std::optional<TextValue>)> fn,bool adding){
        auto* dialog=new TextDialog;
        dialog->callback=std::move(fn);
        if(!dialog->setup(initial,adding)){delete dialog;return nullptr;}
        dialog->autorelease();return dialog;
    }
    bool setup(Item const& initial,bool adding){
        constexpr float w=328,h=236;
        if(!Popup::init(w,h))return false;
        setTitle(adding?"Nuevo texto":"Editar texto");
        input=TextInput::createMultiline({w-28,72},"Escribe tu texto","chatFont.fnt");
        input->setMaxCharCount(240);input->setWrap(true);input->setFilter("");
        input->setDisplayEmojis(false);input->setString(adding?"":initial.value);
        input->setPosition({w*.5f,h-75});m_mainLayer->addChild(input);
        auto colorCaption=CCLabelBMFont::create("Color HEX (#RRGGBB)","bigFont.fnt");
        colorCaption->setScale(.34f);colorCaption->setPosition({89,111});m_mainLayer->addChild(colorCaption);
        hex=TextInput::create(105,"FFFFFF","chatFont.fnt");
        hex->setMaxCharCount(7);hex->setFilter("0123456789abcdefABCDEF#");
        hex->setString(hexColor(initial.rgb));hex->setPosition({w-73,111});m_mainLayer->addChild(hex);
        sample=Label::create("Aa","chatFont.fnt");
        sample->setPosition({176,111});sample->setScale(.6f);m_mainLayer->addChild(sample);
        hex->setCallback([this](auto const&){colorChanged();});colorChanged();
        constexpr uint32_t colors[]={0xffffff,0x000000,0xff4343,0xff9633,0xffe657,0x53e56b,0x45d9ff,0x547dff,0xb46aff,0xff7bc5};
        for(size_t i=0;i<std::size(colors);++i){
            auto c=colors[i];auto rgb=tint(c);
            auto* square=CCLayerColor::create({rgb.r,rgb.g,rgb.b,255},23,20);
            auto* swatch=Button::createWithNode(square,[this,c](Button*){hex->setString(hexColor(c));colorChanged();});
            swatch->setPosition({29.f+30.f*float(i),76.f});m_mainLayer->addChild(swatch,5);
        }
        message=CCLabelBMFont::create("Elige un color o escribe su codigo.","bigFont.fnt");
        message->setScale(.30f);message->setPosition({w*.5f,48});m_mainLayer->addChild(message);
        auto* ok=Button::createWithNode(ButtonSprite::create("Aplicar"),[this](Button*){complete();});
        ok->setScale(.7f);ok->setPosition({w*.5f,22});m_mainLayer->addChild(ok,5);
        return true;
    }
    void onClose(CCObject* sender)override{
        if(input)input->unfocus();if(hex)hex->unfocus();
        if(!done){done=true;if(callback)callback(std::nullopt);}
        Popup::onClose(sender);
    }
};

class Editor final:public CCLayer{
    pt::Layout draft;
    std::vector<Ref<CCNode>> hidden;
    PauseLayer* pauseLayer=nullptr;
    GLubyte opacity=0;
    Canvas* preview=nullptr;
    CCDrawNode* border=nullptr;
    CCNode* toolbar=nullptr;
    CCLabelBMFont *hint=nullptr,*count=nullptr,*lockText=nullptr;
    Point screen{};
    size_t selected=none;
    bool bottom=true,closed=false,modal=false;
    Clock::time_point confirmUntil{};
    CCTouch *first=nullptr,*second=nullptr,*buttonFinger=nullptr;
    int command=-1;
    Point a{},b{};
    Gesture gesture{};
    struct Range{float start,end;};
    std::array<Range,8> buttons{};
    bool validSelection()const{return selected<draft.items.size();}
    Box bounds(size_t i)const{return preview->bounds(i,draft.items[i]);}
    void text(std::string const& value){
        hint->setString(value.c_str());hint->setScale(std::min(.33f,(screen.x-20.f)/std::max(1.f,hint->getContentSize().width)));
    }
    void selectionBorder(){
        border->clear();
        if(!validSelection())return;
        auto rect=bounds(selected);auto lo=rect.center-rect.half,hi=rect.center+rect.half;
        ccColor4F color=draft.locked?ccColor4F{1.f,.73f,.31f,1.f}:ccColor4F{.26f,.97f,.81f,1.f};
        CCPoint p[]={{lo.x,lo.y},{hi.x,lo.y},{hi.x,hi.y},{lo.x,hi.y}};
        for(int i=0;i<4;++i)border->drawSegment(p[i],p[(i+1)%4],.85f,color);
        if(!draft.locked){border->drawDot(p[1],6.5f,{.03f,.08f,.14f,1.f});border->drawDot(p[1],4.8f,color);}
    }
    void refresh(){
        selectionBorder();
        lockText->setString(draft.locked?"Liberar":"Congelar");
        count->setString(fmt::format("{}/{}",validSelection()?selected+1:0,draft.items.size()).c_str());
        count->setScale(std::min(.43f,(buttons[1].end-buttons[1].start-6)/std::max(1.f,count->getContentSize().width)));
        text(!validSelection()?"Toca + Texto para empezar":draft.locked?"Posiciones congeladas. Toca Liberar para mover.":
            "Arrastra para mover. Pellizca o tira de la esquina. Editar cambia el texto y color.");
        confirmUntil={};
    }
    void setupBar(){
        toolbar=CCNode::create();addChild(toolbar,5);
        toolbar->addChild(CCLayerColor::create({10,18,32,241},screen.x,54));
        constexpr char const* names[]={"+ Texto","0/0","Editar","Congelar","Borrar","Mover barra","Cancelar","Guardar"};
        constexpr float weights[]={.15f,.085f,.11f,.15f,.10f,.145f,.13f,.13f};
        float x=4;
        for(int i=0;i<8;++i){
            float w=(screen.x-8)*weights[i];buttons[i]={x,x+w};
            auto* bg=CCLayerColor::create(i==7?ccColor4B{25,139,106,255}:ccColor4B{36,54,77,255},w-3,27);
            bg->setPosition({x+1.5f,5});toolbar->addChild(bg);
            auto* label=CCLabelBMFont::create(names[i],"bigFont.fnt");
            label->setScale(std::min(.43f,(w-6)/std::max(1.f,label->getContentSize().width)));
            label->setPosition({x+w*.5f,18.5f});
            if(i==4)label->setColor({255,157,151});
            if(i==0)label->setColor({112,249,206});
            toolbar->addChild(label,2);
            if(i==1)count=label;if(i==3)lockText=label;
            x+=w;
        }
        hint=CCLabelBMFont::create("","bigFont.fnt");
        hint->setPosition({screen.x*.5f,43.f});toolbar->addChild(hint,2);
    }
    void restore(){
        if(closed)return;
        closed=true;
        for(auto& n:hidden)if(n->getParent()==pauseLayer)n->setVisible(true);
        if(pauseLayer && getParent()==pauseLayer)pauseLayer->setOpacity(opacity);
        if(auto* canvas=canvasFor(PlayLayer::get()))canvas->setVisible(true);
    }
    void finish(bool keep){
        if(modal)return;
        if(keep && !save(draft)){text("No se pudo guardar. Comprueba el espacio disponible.");return;}
        if(auto* canvas=canvasFor(PlayLayer::get());canvas && keep)canvas->showItems(library());
        restore();removeFromParentAndCleanup(true);
    }
    void edit(bool adding){
        if(modal || (!adding && !validSelection()))return;
        Item initial=adding?Item{}:draft.items[selected];
        size_t index=selected;
        modal=true;setTouchEnabled(false);setKeypadEnabled(false);
        Ref<Editor> self=this;
        auto* popup=TextDialog::make(initial,[self,adding,index](std::optional<TextValue> value){
            if(self->closed || !self->getParent())return;
            self->modal=false;self->setTouchEnabled(true);self->setKeypadEnabled(true);
            if(value){
                if(adding){
                    Item item;item.value=std::move(value->text);item.rgb=value->color;
                    self->draft.items.push_back(std::move(item));
                    self->selected=self->draft.items.size()-1;
                    self->preview->append(self->draft.items.back());
                }else if(index<self->draft.items.size()){
                    auto& item=self->draft.items[index];item.value=std::move(value->text);item.rgb=value->color;
                    self->preview->change(index,item);self->selected=index;
                }
            }
            self->refresh();
        },adding);
        if(popup)popup->show();else{modal=false;setTouchEnabled(true);setKeypadEnabled(true);text("No se pudo abrir el editor.");}
    }
    void click(int i){
        if(i==0){edit(true);return;}
        if(i==6){finish(false);return;}
        if(i==7){finish(true);return;}
        if(i==5){bottom=!bottom;toolbar->setPositionY(bottom?0.f:screen.y-54.f);return;}
        if(i==1){if(!draft.items.empty())selected=validSelection()?(selected+1)%draft.items.size():0;refresh();return;}
        if(i==3){draft.locked=!draft.locked;refresh();return;}
        if(!validSelection())return;
        if(i==2){edit(false);return;}
        if(i==4){
            if(Clock::now()>confirmUntil){confirmUntil=Clock::now()+std::chrono::seconds(3);text("Toca Borrar otra vez para quitar este texto.");return;}
            preview->removeItem(selected);draft.items.erase(draft.items.begin()+selected);
            selected=draft.items.empty()?none:draft.items.size()-1;
        }
        refresh();
    }
    Point local(CCTouch* t){auto p=convertToNodeSpace(t->getLocation());return {p.x,p.y};}
    int buttonAt(Point p)const{
        float y=p.y-toolbar->getPositionY();
        if(y<0 || y>36)return -1;
        for(int i=0;i<8;++i)if(p.x>=buttons[i].start && p.x<buttons[i].end)return i;
        return -1;
    }
    void end(CCTouch* t,bool cancel){
        if(t==buttonFinger){
            buttonFinger=nullptr;int op=command;command=-1;
            if(!cancel && op>=0 && buttonAt(local(t))==op)click(op);
            return;
        }
        if(t==first){first=second;second=nullptr;a=b;}
        else if(t==second)second=nullptr;else return;
        if(first && validSelection())gesture={draft.items[selected],a,{},false};
    }
public:
    static void open(PauseLayer* pause){
        if(pause->getChildByID("text-editor"_spr))return;
        auto* node=new Editor;
        if(!node->init()){delete node;return;}
        node->autorelease();node->setID("text-editor"_spr);node->setup(pause);pause->addChild(node,9999);
    }
    void setup(PauseLayer* pause){
        pauseLayer=pause;opacity=pause->getOpacity();screen=screenSize();
        for(auto* node:CCArrayExt<CCNode*>(pause->getChildren()))if(node->isVisible()){hidden.emplace_back(node);node->setVisible(false);}
        pause->setOpacity(0);
        if(auto* canvas=canvasFor(PlayLayer::get()))canvas->setVisible(false);
        draft=library();selected=draft.items.empty()?none:draft.items.size()-1;
        preview=Canvas::make();addChild(preview);preview->showItems(draft);
        border=CCDrawNode::create();addChild(border,2);setupBar();refresh();
        setTouchEnabled(true);setKeypadEnabled(true);
    }
    void onExit()override{restore();CCLayer::onExit();}
    void keyBackClicked()override{if(!modal)finish(false);}
    void registerWithTouchDispatcher()override{
        CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this,-1000000,true);
    }
    bool ccTouchBegan(CCTouch* t,CCEvent*)override{
        if(modal)return false;
        auto p=local(t);
        if(buttonFinger || second)return true;
        if(first){
            if(validSelection() && !draft.locked){second=t;b=p;gesture={draft.items[selected],a,b,false};}
            return true;
        }
        if(p.y>=toolbar->getPositionY() && p.y<=toolbar->getPositionY()+54){buttonFinger=t;command=buttonAt(p);return true;}
        bool corner=validSelection() && !draft.locked && distance(p,bounds(selected).grip())<12.f;
        if(!corner && !(validSelection() && bounds(selected).hit(p))){
            size_t chosen=none;
            for(size_t i=draft.items.size();i>0;--i)if(bounds(i-1).hit(p)){chosen=i-1;break;}
            if(chosen==none)return true;
            selected=chosen;
        }
        refresh();
        if(!validSelection() || draft.locked)return true;
        first=t;a=p;gesture={draft.items[selected],a,{},corner};return true;
    }
    void ccTouchMoved(CCTouch* t,CCEvent*)override{
        if(!validSelection() || !first || modal || draft.locked)return;
        if(t==first)a=local(t);else if(t==second)b=local(t);else return;
        auto& item=draft.items[selected];if(second)gesture.pinch(item,screen,a,b);else gesture.drag(item,screen,a);
        preview->apply(selected,item);selectionBorder();
    }
    void ccTouchEnded(CCTouch* t,CCEvent*)override{end(t,false);}
    void ccTouchCancelled(CCTouch* t,CCEvent*)override{end(t,true);}
};
}
class $modify(PandaTextPlay,PlayLayer){
    bool init(GJGameLevel* level,bool dontCreateObjects){
        if(!PlayLayer::init(level,dontCreateObjects))return false;
        if(auto* canvas=Canvas::make()){canvas->setID("text-overlay"_spr);canvas->showItems(library());addChild(canvas,96);}
        return true;
    }
};
class $modify(PandaTextPause,PauseLayer){
    void customSetup(){
        PauseLayer::customSetup();if(!PlayLayer::get())return;
        auto* menu=CCMenu::create();menu->setID("text-pause-menu"_spr);menu->setPosition({0.f,0.f});
        auto* face=ButtonSprite::create("PandaText");
        auto* item=CCMenuItemSpriteExtra::create(face,this,menu_selector(PandaTextPause::openText));
        item->m_baseScale=std::min(.57f,96.f/std::max(1.f,face->getContentSize().width));
        item->setScale(item->m_baseScale);item->setPosition({screenSize().x-66.f,85.f});
        menu->addChild(item);addChild(menu,111);
    }
    void openText(CCObject*){if(PlayLayer::get())Editor::open(this);}
};
