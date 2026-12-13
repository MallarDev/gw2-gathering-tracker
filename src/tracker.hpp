#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace gt {
using Time = std::int64_t; // unix seconds
struct Vec { float x{},y{},z{}; bool operator==(const Vec& b)const{return x==b.x&&y==b.y&&z==b.z;} };
inline float distance(Vec a,Vec b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
inline int count(unsigned map){return map==51?4:map==65?5:0;}
struct Character { bool watch=false,quick=false; bool operator==(const Character& b)const{return watch==b.watch&&quick==b.quick;} };
struct Farm { std::array<Time,5> nodes{}; Time inferred{}; bool operator==(const Farm& f)const{return nodes==f.nodes&&inferred==f.inferred;} };
using Key=std::pair<std::string,unsigned>;
struct Context { std::string name; unsigned map{},instance{}; bool operator==(const Context& b)const{return name==b.name&&map==b.map&&instance==b.instance;} };
struct Tracker {
 std::map<std::string,Character> characters;
 std::map<unsigned,std::vector<Vec>> points;
 std::map<Key,Farm> farms;
 int cooldown=3600; float seconds=2.8f, radius=3.f; bool infer=true;
 std::optional<Context> context; std::optional<int> pending; Vec start{}; double started{},lastFrame{}; bool hadFrame=false;
 Time visitLast{}; bool dirty=false;
 void cancel(){pending.reset();}
 void suspend(){cancel();hadFrame=false;} // loading/disconnect is not a completed visit
 void disconnect(){suspend();context.reset();visitLast=0;}
 void enter(Context c){
  if(context&&*context==c)return;
  if(context&&infer&&visitLast&&(context->name!=c.name||context->map!=c.map)){
   auto& farm=farms[{context->name,context->map}];
   if(visitLast>farm.inferred){farm.inferred=visitLast;dirty=true;}
  }
  cancel();visitLast=0;hadFrame=false;context=c;
  if(characters.try_emplace(c.name).second)dirty=true;
 }
 int nearest(Vec p)const{
  if(!context)return -1; auto it=points.find(context->map); if(it==points.end())return -1;
  float best=radius;int n=-1;for(int i=0;i<(int)it->second.size();i++){float d=distance(p,it->second[i]);if(d<=best){best=d;n=i;}}return n;
 }
 void frame(double mono,Time wall,Vec pos,bool interaction,bool eligible){
  bool gap=hadFrame&&(mono-lastFrame>0.5||mono<lastFrame);lastFrame=mono;hadFrame=true;
  if(gap||!context||!eligible||!count(context->map)||!characters[context->name].watch){cancel();return;}
  auto& c=characters[context->name]; auto& f=farms[{context->name,context->map}];
  if(pending){
   if(distance(pos,start)>0.45f||nearest(pos)!=*pending){cancel();return;}
   if(mono-started>=seconds/(c.quick?1.5:1.0)){
    f.nodes[*pending]=wall;visitLast=wall;dirty=true;cancel();
   }
   return;
  }
  if(interaction){int n=nearest(pos);if(n>=0&&(!f.nodes[n]||wall-f.nodes[n]>=cooldown)){pending=n;start=pos;started=mono;}}
 }
 Time remaining(Time last,Time now)const{return last?std::clamp<Time>(last+cooldown-now,0,cooldown):0;}
 std::optional<Time> readyStamp(const Farm& f,unsigned map,Time now)const{if(!count(map))return {};Time latest=0;for(int i=0;i<count(map);++i){Time last=std::max(f.nodes[i],f.inferred);if(!last||remaining(last,now))return {};latest=std::max(latest,last);}return latest;}
};
}
