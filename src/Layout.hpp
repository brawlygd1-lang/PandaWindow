#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <sstream>
#include <locale>
#include <iomanip>
#include <optional>

namespace pt {
constexpr float minSize=.018f,maxSize=.45f;
constexpr size_t maxTextBytes=1024;
struct Point {float x=0,y=0;};
inline Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y};}
inline Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y};}
inline Point operator*(Point a,float b){return {a.x*b,a.y*b};}
inline float distance(Point a,Point b){return std::hypot(a.x-b.x,a.y-b.y);}
struct Item {
    std::string value="Texto";
    float x=.5f,y=.5f,size=.066f;
    uint32_t rgb=0xffffff;
};
struct Layout {bool locked=false;std::vector<Item> items;};
struct Box {
    Point center,half;
    bool hit(Point p) const {
        return std::abs(center.x-p.x)<=std::max(half.x,10.f) &&
               std::abs(center.y-p.y)<=std::max(half.y,10.f);
    }
    Point grip() const{return {center.x+half.x,center.y-half.y};}
};
inline Box box(Item const& item,Point screen,Point dimensions,float lineHeight) {
    float scale=screen.y*item.size/std::max(1.f,lineHeight);
    return {{screen.x*item.x,screen.y*item.y},dimensions*(scale*.5f)};
}
inline void place(Item& item,Point screen,Point center,float size){
    if(screen.x<=0 || screen.y<=0)return;
    item.x=std::clamp(center.x/screen.x,0.f,1.f);
    item.y=std::clamp(center.y/screen.y,0.f,1.f);
    item.size=std::clamp(size,minSize,maxSize);
}
struct Gesture {
    Item base;
    Point a,b;
    bool corner=false;
    void drag(Item& item,Point screen,Point p)const{
        Point center{base.x*screen.x,base.y*screen.y};
        if(corner)place(item,screen,center,base.size*distance(center,p)/std::max(1.f,distance(center,a)));
        else place(item,screen,center+(p-a),base.size);
    }
    void pinch(Item& item,Point screen,Point p,Point q)const{
        Point center{base.x*screen.x,base.y*screen.y};
        float size=std::clamp(base.size*distance(p,q)/std::max(2.f,distance(a,b)),minSize,maxSize);
        place(item,screen,(p+q)*.5f+(center-(a+b)*.5f)*(size/base.size),size);
    }
};
inline std::optional<uint32_t> parseColor(std::string_view s){
    if(!s.empty() && s.front()=='#')s.remove_prefix(1);
    if(s.size()!=6)return {};
    uint32_t value=0;
    for(char c:s){
        int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
        if(n<0)return {};
        value=(value<<4)|uint32_t(n);
    }
    return value;
}
inline std::string hexColor(uint32_t c){
    std::ostringstream out;out<<std::uppercase<<std::hex<<std::setw(6)<<std::setfill('0')<<(c&0xffffff);
    return out.str();
}
inline bool validText(std::string const& s){
    if(s.empty() || s.size()>maxTextBytes)return false;
    bool visible=false;
    for(unsigned char c:s){if(c<32 && c!='\n' && c!='\t' && c!='\r')return false;if(c>32)visible=true;}
    return visible;
}
inline bool valid(Item const& i){
    return validText(i.value) && i.rgb<=0xffffff && i.x>=0 && i.x<=1 && i.y>=0 && i.y<=1 &&
        i.size>=minSize && i.size<=maxSize;
}
inline std::string encode(Layout const& layout){
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<"PT1 "<<layout.locked<<' '<<layout.items.size()<<'\n'<<std::setprecision(9);
    for(auto const& i:layout.items)out<<i.x<<' '<<i.y<<' '<<i.size<<' '<<i.rgb<<' '<<std::quoted(i.value)<<'\n';
    return out.str();
}
inline std::optional<Layout> decode(std::string const& bytes){
    std::istringstream in(bytes);in.imbue(std::locale::classic());
    std::string version;Layout layout;size_t count=0;
    if(!(in>>version>>layout.locked>>count) || version!="PT1" || count>bytes.size()/10)return {};
    for(size_t j=0;j<count;++j){
        Item i;
        if(!(in>>i.x>>i.y>>i.size>>i.rgb>>std::quoted(i.value)) || !valid(i))return {};
        layout.items.push_back(std::move(i));
    }
    in>>std::ws;
    if(!in.eof())return {};
    return layout;
}
}
