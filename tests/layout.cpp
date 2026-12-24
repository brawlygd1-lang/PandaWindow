#include "../src/Layout.hpp"
#include <cassert>
int main(){
    using namespace pt;
    assert(parseColor("#ff209A")==0xff209a && parseColor("000000")==0 && !parseColor("00000Z") && !parseColor("fff"));
    assert(hexColor(0x00ab01)=="00AB01");
    Item i{"Hola, \"amigo\"\n¡Gracias! \\ :3",.5f,.5f,.1f,0xf8e395};
    Point screen{640,320};Gesture g{i,{300,160},{340,160}};
    g.drag(i,screen,{364,192});
    assert(std::abs(i.x-.6f)<.001f && std::abs(i.y-.6f)<.001f);
    g.pinch(i,screen,{280,160},{360,160});
    assert(std::abs(i.size-.2f)<.001f && i.x==.5f && i.y==.5f);
    g.corner=true;g.drag(i,screen,{260,160});assert(std::abs(i.size-.3f)<.001f);
    auto b=box(i,screen,{180,30},30);assert(b.half.x==6*b.half.y && b.hit(b.center));
    Layout l{true,{i}};auto saved=encode(l);auto loaded=decode(saved);
    assert(loaded && loaded->locked && encode(*loaded)==saved);
    for(int k=0;k<1000;++k)l.items.push_back(i);
    assert(decode(encode(l))->items.size()==1001);
    assert(!decode("PT1 1 500") && !decode("PT1 0 1\n0 0 99 0 \"bad\"") && !decode("PT1 0 0 garbage"));
    assert(!validText("  \n") && !validText(std::string(1025,'a')));
}
