#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <limits>
#include <new>
#include <unordered_set>
#include <thread>
#include "Layout.hpp"

using namespace geode::prelude;
namespace {
using namespace piart;
using Clock = std::chrono::steady_clock;
struct Art {
    Point pixels;
    std::vector<Ref<CCTexture2D>> frames;
    std::vector<int> ends;
};
using Asset = std::shared_ptr<Art>;
struct LayerItem { Item item; Asset art; };
using Layout = std::vector<LayerItem>;
constexpr auto noSelection = std::numeric_limits<size_t>::max();
Point assetSize(LayerItem const& item){return item.art?item.art->pixels:Point{1.f,1.f};}
std::unordered_set<uint64_t> idsOf(Layout const& items){
    std::unordered_set<uint64_t> ids;
    ids.reserve(items.size());
    for(auto const& entry:items) ids.insert(entry.item.id);
    return ids;
}

Point screenSize() {
    auto s=CCDirector::sharedDirector()->getWinSize();
    return {s.width,s.height};
}
CCPoint cc(Point p){return {p.x,p.y};}
auto layoutPath(){return Mod::get()->getSaveDir() / "layout.pi";}
auto mediaPath(uint64_t id){
    auto s=(Mod::get()->getSaveDir()/fmt::format("art-{}.pim",id)).string();
    return std::filesystem::path(std::u8string(reinterpret_cast<char8_t const*>(s.data()),s.size()));
}
std::string readBytes(uint64_t id){
    std::ifstream in(mediaPath(id),std::ios::binary|std::ios::ate);
    if(!in) return {};
    auto n=static_cast<std::streamoff>(in.tellg());
    if(n<20 || n>static_cast<std::streamoff>(itemBytes+1024)) return {};
    std::string bytes(size_t(n),'\0');
    in.seekg(0);
    if(!in.read(bytes.data(),n)) return {};
    return bytes;
}
bool writeBytes(uint64_t id,Media const& m){
    auto data=pack(m);
    if(data.empty()) return false;
    std::ofstream out(mediaPath(id),std::ios::binary|std::ios::trunc);
    if(!out.write(data.data(),static_cast<std::streamsize>(data.size()))) return false;
    out.close();
    return out && readBytes(id)==data;
}
void eraseAsset(uint64_t id){
    std::error_code ec;
    std::filesystem::remove(mediaPath(id),ec);
}
Asset upload(Media const& media){
    if(!media.valid()) return {};
    auto art=std::make_shared<Art>();
    art->pixels={float(media.width),float(media.height)};
    art->frames.reserve(media.durations.size());
    art->ends.reserve(media.durations.size());
    int total=0;
    size_t stride=size_t(media.width)*media.height*4;
    for(size_t i=0;i<media.durations.size();++i){
        auto* tex=new CCTexture2D();
        if(!tex->initWithData(media.pixels.data()+stride*i,kCCTexture2DPixelFormat_RGBA8888,
              media.width,media.height,{float(media.width),float(media.height)})){
            tex->release();
            return {};
        }
        art->frames.emplace_back(tex);
        tex->release();
        total+=media.durations[i];
        art->ends.push_back(total);
    }
    return art;
}
Layout& library(){
    // Reuse textures for every level in this process. No game objects are cached.
    static Layout items=[]{
        Layout loaded;
        auto data=file::readString(layoutPath());
        if(data.isOk()){
            for(auto item:decodeLayout(data.unwrap())){
                Asset art;
                try {
                    art=upload(unpack(readBytes(item.id)));
                } catch (std::bad_alloc const&) {
                    // Preserve the layout even when a texture cannot fit in memory.
                }
                if(!art) log::warn("PandaImages: could not load image {}; preserving its saved layer",item.id);
                loaded.push_back({item,std::move(art)});
            }
        }
        return loaded;
    }();
    return items;
}
bool commit(Layout const& edited){
    std::vector<Item> items;
    for(auto const& entry:edited) items.push_back(entry.item);
    auto kept=idsOf(edited);
    Layout next=edited;
    if(file::writeStringSafe(layoutPath(),encode(items)).isErr()) return false;
    auto& previous=library();
    for(auto const& a:previous) if(!kept.contains(a.item.id)) eraseAsset(a.item.id);
    previous.swap(next);
    return true;
}

// A display-only node. It never registers as a touch, mouse or keyboard delegate.
class Canvas final : public CCNode {
    struct Movie { CCSprite* sprite; Asset art; size_t shown=0; };
    std::vector<CCNode*> sprites;
    std::vector<Movie> movies;
    double elapsed=0;
public:
    static Canvas* make(){
        auto* c=new Canvas();
        if(!c->init()){delete c;return nullptr;}
        c->autorelease();
        return c;
    }
    void apply(size_t i,LayerItem const& a) {
        auto rect=box(a.item,screenSize(),assetSize(a));
        auto* s=sprites[i];
        s->setPosition(cc(rect.center));
        s->setScale(2.f*rect.half.x/std::max(.01f,s->getContentSize().width));
    }
    void showItems(Layout const& items) {
        unscheduleUpdate();
        removeAllChildrenWithCleanup(true);
        sprites.clear();movies.clear();elapsed=0;
        for(auto const& a:items) appendItem(a);
    }
    void appendItem(LayerItem const& a){
        auto* sprite=a.art?CCSprite::createWithTexture(a.art->frames.front().data()):nullptr;
        // A missing texture leaves its layer selectable and removable in the editor.
        auto* node=sprite?static_cast<CCNode*>(sprite):CCNode::create();
        node->setAnchorPoint({.5f,.5f});
        addChild(node);
        sprites.push_back(node);
        apply(sprites.size()-1,a);
        if(sprite && a.art->frames.size()>1){
            bool first=movies.empty();
            movies.push_back({sprite,a.art,0});
            if(first) scheduleUpdate();
        }
    }
    void removeItem(size_t index){
        auto* node=sprites.at(index);
        std::erase_if(movies,[node](auto const& movie){return movie.sprite==node;});
        if(movies.empty()) unscheduleUpdate();
        sprites.erase(sprites.begin()+index);
        node->removeFromParentAndCleanup(true);
    }
    void update(float dt) override {
        if(!isVisible() || !std::isfinite(dt) || dt<=0) return;
        elapsed+=double(dt)*1000.;
        for(auto& movie:movies){
            auto const& ends=movie.art->ends;
            int ms=int(std::fmod(elapsed,double(ends.back())));
            auto idx=size_t(std::upper_bound(ends.begin(),ends.end(),ms)-ends.begin());
            if(idx==movie.shown || idx>=ends.size()) continue;
            movie.sprite->setTexture(movie.art->frames[idx].data());
            movie.shown=idx;
        }
    }
};
Canvas* getCanvas(PlayLayer* play){
    if(!play) return nullptr;
    return static_cast<Canvas*>(play->getChildByID("accessories"_spr));
}
class ImageEditor final : public CCLayer {
    Layout draft;
    std::vector<Ref<CCNode>> hidden;
    std::vector<uint64_t> added;
    PauseLayer* pauseLayer=nullptr;
    GLubyte opacity=0;
    Canvas* preview=nullptr;
    CCDrawNode* border=nullptr;
    CCNode* toolbar=nullptr;
    CCLabelBMFont* hint=nullptr;
    CCLabelBMFont* number=nullptr;
    CCLabelBMFont* lockText=nullptr;
    Point screen{};
    size_t selection=noSelection;
    bool bottom=true, picking=false, closed=false;
    std::future<Media> decoding;
    Clock::time_point confirmUntil{};
    CCTouch *first=nullptr,*second=nullptr,*buttonFinger=nullptr;
    int action=-1;
    Point a{},b{};
    Gesture gesture{};
    struct Button {float start,end;};
    std::array<Button,7> buttons{};
    bool valid() const {return selection<draft.size();}
    bool busy() const {return picking || decoding.valid();}
    Box bounds(size_t i) const {return box(draft[i].item,screen,assetSize(draft[i]));}
    void text(std::string const& value){
        hint->setString(value.c_str());
        hint->setScale(std::min(.33f,(screen.x-24.f)/std::max(1.f,hint->getContentSize().width)));
    }
    void drawSelection(){
        border->clear();
        if(!valid()) return;
        auto rect=bounds(selection);
        auto lo=rect.center-rect.half,hi=rect.center+rect.half;
        bool locked=draft[selection].item.locked;
        ccColor4F color=locked?ccColor4F{1.f,.73f,.31f,1.f}:ccColor4F{.26f,.97f,.81f,1.f};
        CCPoint p[]={{lo.x,lo.y},{hi.x,lo.y},{hi.x,hi.y},{lo.x,hi.y}};
        for(int i=0;i<4;++i) border->drawSegment(p[i],p[(i+1)%4],.85f,color);
        if(!locked) {
            border->drawDot(p[1],6.5f,{.03f,.08f,.14f,1.f});
            border->drawDot(p[1],4.8f,color);
        }
    }
    void refresh(){
        drawSelection();
        bool locked=valid() && draft[selection].item.locked;
        lockText->setString(locked?"Liberar":"Congelar");
        number->setString(fmt::format("Capa {}/{}",valid()?selection+1:0,draft.size()).c_str());
        number->setScale(std::min(.43f,(buttons[1].end-buttons[1].start-10.f)/std::max(1.f,number->getContentSize().width)));
        text(!valid()?"Toca + Imagen para empezar":!draft[selection].art?"Imagen no disponible. Se conserva en el guardado.":locked?"Todo congelado. Toca Liberar para editar.":
             "Arrastra para mover. Pellizca o tira de la esquina para ajustar.");
        confirmUntil={};
    }
    void rebuild(){preview->showItems(draft);refresh();}
    void setupBar(){
        toolbar=CCNode::create();addChild(toolbar,5);
        toolbar->addChild(CCLayerColor::create({10,18,32,241},screen.x,54.f));
        auto addLabel=[&](char const* name,float x,float y,float width,ccColor3B color){
            auto* l=CCLabelBMFont::create(name,"bigFont.fnt");
            l->setScale(std::min(.43f,width/std::max(1.f,l->getContentSize().width)));
            l->setPosition({x,y});l->setColor(color);toolbar->addChild(l,2);
            return l;
        };
        constexpr char const* names[]={"+ Imagen","Capa 0/0","Congelar","Borrar","Mover barra","Cancelar","Guardar"};
        constexpr float weights[]={.16f,.15f,.15f,.11f,.15f,.14f,.14f};
        float x=4.f;
        for(int i=0;i<7;++i) {
            float w=(screen.x-8)*weights[i];
            buttons[i]={x,x+w};
            auto bg=CCLayerColor::create(i==6?ccColor4B{25,139,106,255}:ccColor4B{36,54,77,255},w-3,27);
            bg->setPosition({x+1.5f,5.f});toolbar->addChild(bg);
            auto* label=addLabel(names[i],x+w*.5f,18.5f,w-10.f,
                i==3?ccColor3B{255,157,151}:i==0?ccColor3B{112,249,206}:ccColor3B{250,252,255});
            if(i==1) number=label;
            if(i==2) lockText=label;
            x+=w;
        }
        hint=addLabel("",screen.x*.5f,43.f,screen.x-24.f,{197,223,242});
    }
    void restore(){
        if(closed) return;
        closed=true;
        auto kept=idsOf(library());
        for(auto id:added) if(!kept.contains(id)) eraseAsset(id);
        for(auto& node:hidden) if(node->getParent()==pauseLayer) node->setVisible(true);
        if(pauseLayer && getParent()==pauseLayer) pauseLayer->setOpacity(opacity);
        if(auto* canvas=getCanvas(PlayLayer::get())) canvas->setVisible(true);
    }
    void finish(bool save){
        if(save && busy()){text("Espera a que termine la importacion.");return;}
        if(save && !commit(draft)){text("No se pudo guardar. Comprueba el espacio disponible.");return;}
        if(auto* canvas=getCanvas(PlayLayer::get());canvas && save) canvas->showItems(library());
        restore();
        removeFromParentAndCleanup(true);
    }
    void pick(){
        picking=true;
        file::FilePickOptions opts;
        opts.filters.push_back({"Imagenes y videos",{"*.png","*.jpg","*.jpeg","*.bmp","*.tga","*.gif","*.mp4","*.m4v","*.mov"}});
        Ref<ImageEditor> self=this;
        async::spawn(file::pick(file::PickMode::OpenFile,std::move(opts)),[self](file::PickResult result){
            if(self->closed || !self->getParent()) return;
            self->picking=false;
            if(result.isErr()){self->text("Error al abrir el selector.");return;}
            auto path=result.unwrap();
            if(!path){self->refresh();return;}
            self->text("Preparando archivo...");
            std::promise<Media> work;
            self->decoding=work.get_future();
            std::thread([promise=std::move(work),name=path->string()]() mutable {
                try {promise.set_value(readMedia(name));}
                catch (std::bad_alloc const&) {promise.set_value(Media::fail("Memoria insuficiente para este archivo."));}
                catch (std::exception const&) {promise.set_value(Media::fail("No se pudo preparar el archivo."));}
            }).detach();
            self->scheduleUpdate();
        });
    }
    void click(int i){
        if(i==5){finish(false);return;}
        if(busy()) return;
        if(i==6){finish(true);return;}
        if(i==4){bottom=!bottom;toolbar->setPositionY(bottom?0.f:screen.y-54.f);return;}
        if(i==0){pick();return;}
        if(!valid()) return;
        if(i==1) selection=(selection+1)%draft.size();
        if(i==2) lockAll(draft,!draft.front().item.locked);
        if(i==3){
            if(Clock::now()>confirmUntil){
                confirmUntil=Clock::now()+std::chrono::seconds(3);
                text("Toca Borrar otra vez para quitar esta imagen.");return;
            }
            preview->removeItem(selection);
            draft.erase(draft.begin()+selection);
            selection=draft.empty()?noSelection:draft.size()-1;
            refresh();return;
        }
        refresh();
    }
    int buttonAt(Point p) const {
        float y=p.y-toolbar->getPositionY();
        if(y<0 || y>36) return -1;
        for(int i=0;i<7;++i) if(p.x>=buttons[i].start && p.x<buttons[i].end) return i;
        return -1;
    }
    Point local(CCTouch* touch){
        auto p=convertToNodeSpace(touch->getLocation());return {p.x,p.y};
    }
    void endTouch(CCTouch* t,bool cancel){
        if(t==buttonFinger){
            buttonFinger=nullptr;
            int op=action;action=-1;
            if(!cancel && op>=0 && buttonAt(local(t))==op) click(op);
            return;
        }
        if(t==first){first=second;second=nullptr;a=b;}
        else if(t==second) second=nullptr;
        else return;
        if(first && valid()) gesture={draft[selection].item,a,{},false};
    }
public:
    static void open(PauseLayer* pause){
        if(pause->getChildByID("editor"_spr)) return;
        auto* dialog=new ImageEditor;
        if(!dialog->init()){delete dialog;return;}
        dialog->autorelease();
        dialog->setID("editor"_spr);
        dialog->setup(pause);
        pause->addChild(dialog,9999);
    }
    void setup(PauseLayer* pause){
        pauseLayer=pause;opacity=pause->getOpacity();
        screen=screenSize();
        for(auto* node:CCArrayExt<CCNode*>(pause->getChildren())){
            if(node->isVisible()){hidden.emplace_back(node);node->setVisible(false);}
        }
        pause->setOpacity(0);
        if(auto* canvas=getCanvas(PlayLayer::get())) canvas->setVisible(false);
        draft=library();
        if(!draft.empty()) lockAll(draft,draft.front().item.locked);
        selection=draft.empty()?noSelection:draft.size()-1;
        preview=Canvas::make();addChild(preview);
        border=CCDrawNode::create();addChild(border,2);
        setupBar();rebuild();
        setTouchEnabled(true);
        setKeypadEnabled(true);
    }
    void onExit() override {restore();CCLayer::onExit();}
    void keyBackClicked() override {finish(false);}
    void registerWithTouchDispatcher() override {
        CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this,-1000000,true);
    }
    bool ccTouchBegan(CCTouch* t,CCEvent*) override {
        auto p=local(t);
        if(buttonFinger || second) return true;
        if(first) {
            if(valid() && !draft[selection].item.locked) {
                second=t;b=p;gesture={draft[selection].item,a,b,false};
            }
            return true;
        }
        if(p.y>=toolbar->getPositionY() && p.y<=toolbar->getPositionY()+54){
            buttonFinger=t;action=buttonAt(p);return true;
        }
        if(busy()) return true;
        bool corner=valid() && !draft[selection].item.locked && distance(p,bounds(selection).grip())<12.f;
        if(!corner && !(valid() && bounds(selection).hit(p))){
            size_t chosen=noSelection;
            for(size_t i=draft.size();i>0;--i)
                if(bounds(i-1).hit(p)){chosen=i-1;break;}
            if(chosen==noSelection) return true;
            selection=chosen;
        }
        refresh();
        if(draft[selection].item.locked) return true;
        first=t;a=p;
        gesture={draft[selection].item,a,{},corner};
        return true;
    }
    void ccTouchMoved(CCTouch* t,CCEvent*) override {
        if(!valid() || !first) return;
        if(t==first) a=local(t);
        else if(t==second) b=local(t);
        else return;
        auto& item=draft[selection];
        if(second) gesture.pinch(item.item,screen,a,b);
        else gesture.drag(item.item,screen,a);
        preview->apply(selection,item);drawSelection();
    }
    void ccTouchEnded(CCTouch* t,CCEvent*) override {endTouch(t,false);}
    void ccTouchCancelled(CCTouch* t,CCEvent*) override {endTouch(t,true);}
    void update(float) override {
        if(!decoding.valid() || decoding.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        unscheduleUpdate();
        auto media=decoding.get();
        if(!media.valid()){text(media.error.empty()?"Imagen incompatible.":media.error);return;}
        Asset art;
        try {art=upload(media);}
        catch (std::bad_alloc const&) {text("Memoria insuficiente para cargar esta imagen.");return;}
        if(!art){text("El dispositivo no pudo cargar la textura.");return;}
        uint64_t id=static_cast<uint64_t>(Clock::now().time_since_epoch().count())|1;
        std::error_code ec;
        while(std::filesystem::exists(mediaPath(id),ec)) ++id;
        if(ec || !writeBytes(id,media)){if(!ec)eraseAsset(id);text("No se pudo guardar la imagen.");return;}
        added.push_back(id);
        Item entry{id};
        entry.locked=!draft.empty() && draft.front().item.locked;
        draft.push_back({entry,art});
        selection=draft.size()-1;
        preview->appendItem(draft.back());
        refresh();
    }
};
}

class $modify(PandaImagesPlay,PlayLayer){
    bool init(GJGameLevel* level,bool dontCreateObjects){
        if(!PlayLayer::init(level,dontCreateObjects)) return false;
        if(auto* canvas=Canvas::make()){
            canvas->setID("accessories"_spr);
            canvas->showItems(library());
            addChild(canvas,95);
        }
        return true;
    }
};
class $modify(PandaImagesPause,PauseLayer){
    void customSetup(){
        PauseLayer::customSetup();
        if(!PlayLayer::get()) return;
        auto* menu=CCMenu::create();
        menu->setID("pause-menu"_spr);
        menu->setPosition({0.f,0.f});
        auto* face=ButtonSprite::create("PandaImages");
        auto* item=CCMenuItemSpriteExtra::create(face,this,menu_selector(PandaImagesPause::openImages));
        item->m_baseScale=std::min(.57f,96.f/std::max(1.f,face->getContentSize().width));
        item->setScale(item->m_baseScale);
        item->setPosition({screenSize().x-66.f,54.f});
        menu->addChild(item);
        addChild(menu,110);
    }
    void openImages(CCObject*){if(PlayLayer::get()) ImageEditor::open(this);}
};
