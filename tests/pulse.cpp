#include "../src/Core.hpp"
#include <cassert>
#include <iostream>
int main(){
 using namespace pulse;
 for(int i=0;i<2;i++)for(int j=1;j<=220;j++){
  int b=i?221-j:j;
  unsigned expected=b<120?0xffffff:b<140?0xffe044:b<160?0xff922f:b<180?0xff4159:0xba73ff;
  assert(color(b)==expected);
 }
 Attempt a;a.begin(35);a.end(47,100);a.end(49,120);
 assert(a.finish(167,148));assert(a.finish(184,150));
 auto rows=decode(encode(a.e));assert(rows.size()==1&&rows[0].percent==47&&rows[0].when==100&&rows[0].a==184&&rows[0].b==150);
 a.begin(47);a.end(35,145);assert(!a.finish(200,0));
 a.begin(47);a.end(48,146);assert(!a.finish(0,0));
 a.begin(47);a.end(100,147);assert(a.finish(130,0));assert(a.e.b==0&&a.e.a==130);
 std::cout<<"Colors in both directions, attempt boundaries, post-death peaks, 2P and local records OK\n";
}
