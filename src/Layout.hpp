#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <sstream>
#include <locale>
#include <iomanip>
#include <unordered_set>

namespace piart {
constexpr size_t MiB = 1024u * 1024u;
constexpr size_t itemBytes = 32 * MiB;
constexpr int maxAnimationMs = 6000;
constexpr int maxFrames = 240;
struct Point { float x=0,y=0; };
inline Point operator+(Point a,Point b) { return {a.x+b.x,a.y+b.y}; }
inline Point operator-(Point a,Point b) { return {a.x-b.x,a.y-b.y}; }
inline Point operator*(Point a,float b) { return {a.x*b,a.y*b}; }
inline float distance(Point a,Point b) { return std::hypot(a.x-b.x,a.y-b.y); }
struct Item {
    uint64_t id=0;
    float x=.5f,y=.5f,extent=.38f;
    bool locked=false;
};
template <class Entries>
void lockAll(Entries& entries, bool state) {
    for(auto& entry:entries) entry.item.locked=state;
}
struct Box {
    Point center, half;
    bool hit(Point p) const {
        return std::abs(center.x-p.x)<=std::max(half.x,9.f) &&
               std::abs(center.y-p.y)<=std::max(half.y,9.f);
    }
    Point grip() const { return {center.x+half.x,center.y-half.y}; }
};
inline Box box(Item const& i, Point screen, Point pixels) {
    float scale = screen.y * i.extent / (2*std::max(pixels.x,pixels.y));
    return {{screen.x*i.x,screen.y*i.y},pixels*scale};
}
inline void place(Item& item, Point screen, Point center, float extent) {
    if (item.locked) return;
    item.extent=std::clamp(extent,.055f,2.5f);
    item.x=std::clamp(center.x/screen.x,0.f,1.f);
    item.y=std::clamp(center.y/screen.y,0.f,1.f);
}
struct Gesture {
    Item base;
    Point a,b;
    bool corner=false;
    void drag(Item& i,Point screen,Point p) const {
        Point center{base.x*screen.x,base.y*screen.y};
        if (corner) place(i,screen,center,base.extent*distance(center,p)/std::max(1.f,distance(center,a)));
        else place(i,screen,center+(p-a),base.extent);
    }
    void pinch(Item& i, Point screen, Point p, Point q) const {
        Point center{base.x*screen.x,base.y*screen.y};
        float size=std::clamp(base.extent*distance(p,q)/std::max(2.f,distance(a,b)),.055f,2.5f);
        place(i,screen,(p+q)*.5f+(center-(a+b)*.5f)*(size/base.extent),size);
    }
};
inline std::string encode(std::vector<Item> const& items) {
    std::ostringstream out; out.imbue(std::locale::classic());
    out<<"PI1 "<<items.size()<<'\n'<<std::setprecision(9);
    for(auto const& i:items) out<<i.id<<' '<<i.x<<' '<<i.y<<' '<<i.extent<<' '<<i.locked<<'\n';
    return out.str();
}
inline std::vector<Item> decodeLayout(std::string const& bytes) {
    std::istringstream in(bytes); in.imbue(std::locale::classic());
    std::string version; size_t n;
    // Each record requires at least ten characters. Reject impossible counts
    // without imposing an arbitrary number of images on valid saved layouts.
    if(!(in>>version>>n) || version!="PI1" || n>bytes.size()/10) return {};
    std::vector<Item> items;
    std::unordered_set<uint64_t> ids;
    for(size_t k=0;k<n;++k) {
        Item i;
        if(!(in>>i.id>>i.x>>i.y>>i.extent>>i.locked) || !i.id ||
            !(i.x>=0 && i.x<=1 && i.y>=0 && i.y<=1 && i.extent>=.055f && i.extent<=2.5f)) return {};
        if(!ids.insert(i.id).second) return {};
        items.push_back(i);
    }
    return items;
}
struct Media {
    int width=0,height=0;
    std::vector<int> durations;
    std::vector<uint8_t> pixels;
    std::string error;
    static Media fail(std::string reason){Media m;m.error=std::move(reason);return m;}
    bool valid() const {
        if(width<1 || height<1 || width>1536 || height>1536 || durations.empty() ||
           durations.size()>maxFrames || pixels.size()>itemBytes || !error.empty()) return false;
        for(int ms:durations) if(ms<1 || ms>655350) return false;
        return pixels.size()==size_t(width)*height*4*durations.size();
    }
};
inline std::string pack(Media const& m) {
    if(!m.valid()) return {};
    std::string bytes="PIM1";
    auto put=[&](uint32_t n){for(int b=0;b<4;++b) bytes.push_back(char(n>>(8*b)));};
    put(m.width);put(m.height);put(m.durations.size());
    for(int t:m.durations) put(t);
    bytes.append(reinterpret_cast<char const*>(m.pixels.data()),m.pixels.size());
    return bytes;
}
inline Media unpack(std::string const& bytes) {
    if(bytes.size()<20 || bytes.size()>itemBytes+1024 || !bytes.starts_with("PIM1")) return {};
    size_t pos=4;
    auto get=[&](){uint32_t n=0;for(int b=0;b<4;++b) n|=uint32_t(uint8_t(bytes[pos++]))<<(8*b);return n;};
    Media m;
    auto w=get(),h=get(),n=get();
    if(!n || n>maxFrames || !w || w>1536 || !h || h>1536 ||
        bytes.size()!=16+4*n+size_t(w)*h*n*4) return {};
    m.width=int(w);m.height=int(h);
    for(unsigned i=0;i<n;++i) m.durations.push_back(int(get()));
    m.pixels.assign(bytes.begin()+pos,bytes.end());
    if(!m.valid()) return {};
    return m;
}
Media readMedia(std::string const& path);
}
