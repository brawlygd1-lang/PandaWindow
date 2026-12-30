#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <sstream>
#include <vector>
#include <ctime>
namespace pulse {
constexpr unsigned color(int bpm){
 return bpm>=180?0xBA73FF:bpm>=160?0xFF4159:bpm>=140?0xFF922F:bpm>=120?0xFFE044:0xFFFFFF;
}
struct Entry{
 int percent=0; long long when=0; int a=0,b=0;
};
struct Attempt{
 int previous=0;
 Entry e;
 bool ended=false;
 void begin(int best){previous=best;e={};ended=false;}
 void end(int pct,long long when){if(!ended){ended=true;e.percent=std::clamp(pct,0,100);e.when=when;}}
 bool finish(int p1,int p2){
  e.a=p1;e.b=p2;
  return ended&&e.percent>previous&&(p1>0||p2>0);
 }
};
inline std::vector<Entry> decode(std::string const& s){
 std::istringstream input(s);std::vector<Entry> rows; Entry r;
 while(input>>r.percent>>r.when>>r.a>>r.b)if(r.percent>0&&r.percent<=100&&r.when>0&&r.a>=0&&r.b>=0)rows.push_back(r);
 return rows;
}
inline std::string encode(Entry const& r){
 return std::to_string(r.percent)+" "+std::to_string(r.when)+" "+std::to_string(r.a)+" "+std::to_string(r.b)+"\n";
}
}
