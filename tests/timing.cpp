#include "../src/Layout.hpp"
#include <cassert>
#include <fstream>
#include <filesystem>
int main(){
    using namespace piart;
    Point screen{640,320};
    Item pic{121}; Gesture g{pic,{300,160},{340,160}};
    g.drag(pic,screen,{364,192});
    assert(std::abs(pic.x-.6f)<.001f && std::abs(pic.y-.6f)<.001f);
    g.pinch(pic,screen,{280,160},{360,160});
    assert(pic.x==.5f && pic.y==.5f && pic.extent==.76f);
    g.corner=true;
    g.drag(pic,screen,{260,160});
    assert(std::abs(pic.extent-1.14f)<.001f);
    pic.locked=true;
    struct Entry { Item item; };
    std::vector<Entry> layers{{Item{1}},{Item{2}},{Item{3}}};
    lockAll(layers,true);
    for(auto& layer:layers) {
        auto before=encode({layer.item});
        g.drag(layer.item,screen,{50,50});
        g.pinch(layer.item,screen,{150,20},{190,110});
        assert(layer.item.locked && before==encode({layer.item}));
    }
    lockAll(layers,false);
    for(auto const& layer:layers) assert(!layer.item.locked);
    auto saved=encode({pic});
    g.pinch(pic,screen,{0,0},{20,30});g.drag(pic,screen,{0,10});
    assert(saved==encode({pic}));
    assert(encode(decodeLayout(saved))==saved);
    assert(decodeLayout("PI1 2 1 0 0 1 0 1 0 0 1 0").empty());
    assert(decodeLayout("PI1 1 42 0 0 55 0").empty());
    // Old saves keep their order and all new layouts can exceed ten elements.
    std::vector<Item> many;
    for(uint64_t id=1;id<=10000;++id) many.push_back({id,.25f,.75f,.3f,id%2==0});
    auto encoded=encode(many);
    auto loaded=decodeLayout(encoded);
    assert(loaded.size()==many.size() && encode(loaded)==encoded);
    assert(decodeLayout("PI1 -1").empty());
    assert(decodeLayout("PI1 18446744073709551615").empty());
    assert(decodeLayout(encoded.substr(0,encoded.size()/2)).empty());
    many.push_back(many.front());
    assert(decodeLayout(encode(many)).empty());
    auto b=box(pic,screen,{400,200});assert(b.half.x==2*b.half.y && b.hit(b.center));
    Media m{2,1,{60,140},std::vector<uint8_t>(16,128),{}};
    auto packed=pack(m);
    assert(unpack(packed).pixels==m.pixels && unpack(packed).durations==m.durations);
    for(size_t i=0;i<packed.size();++i) assert(!unpack(packed.substr(0,i)).valid());
    auto gifPath=std::filesystem::temp_directory_path()/"pandaimages-duration-test.gif";
    auto makeGif=[&](unsigned centiseconds){
        std::ofstream out(gifPath,std::ios::binary|std::ios::trunc);
        const unsigned char header[]={71,73,70,56,57,97,1,0,1,0,128,0,0,255,0,0,0,0,0};
        const unsigned char frame[]={0x21,0xf9,4,0,static_cast<unsigned char>(centiseconds&255),
            static_cast<unsigned char>(centiseconds>>8),0,0,0x2c,0,0,0,0,1,0,1,0,0,2,2,0x44,1,0,0x3b};
        out.write(reinterpret_cast<char const*>(header),sizeof(header));
        out.write(reinterpret_cast<char const*>(frame),sizeof(frame));
    };
    makeGif(600);
    auto six=readMedia(gifPath.string());
    assert(six.valid() && six.durations.size()==1 && six.durations[0]==6000);
    makeGif(601);
    auto tooLong=readMedia(gifPath.string());
    assert(!tooLong.valid() && tooLong.error.find("6 segundos")!=std::string::npos);
    std::filesystem::remove(gifPath);
    Media longMovie{240,240,std::vector<int>(120,50),std::vector<uint8_t>(240*240*4*120),{}};
    assert(longMovie.valid() && unpack(pack(longMovie)).valid());
}
