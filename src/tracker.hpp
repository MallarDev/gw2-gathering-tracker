#pragma once
#include "loot.hpp"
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
struct Character { bool watch=false,quick=false,reaping=false; bool operator==(const Character& b)const{return watch==b.watch&&quick==b.quick&&reaping==b.reaping;} };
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
 bool useDrf=false,forceArea=false;
 int logs=0,lastLoot=0,lastNodes=0;
 double lastDrop=0;
 void cancel(){pending.reset();logs=0;lastDrop=0;}
 void observe(const WoodDrop& drop){
  if(!pending||!useDrf||!context||drop.character!=context->name||
     drop.received<started||drop.received>started+seconds+3.0||drop.amount<=0||drop.amount>250)return;
  logs=std::min(1000,logs+drop.amount);
  lastDrop=drop.received;
 }
 void complete(Time wall){
  auto& f=farms[{context->name,context->map}];
  lastLoot=logs;
  lastNodes=1;
  f.nodes[*pending]=wall;
  // An axe normally gives three logs. Six or more suggest multiple nodes.
  // Manual mode trusts the equipped tool when the user selects it.
  int limit=forceArea?count(context->map):std::max(1,lastLoot/3);
  const auto& ps=points.at(context->map);
  std::vector<std::pair<float,int>> nearby;
  for(int i=0;i<int(ps.size());++i){
   float d=distance(start,ps[i]);
   if(i!=*pending&&d<=900.f*.0254f&&!remaining(f.nodes[i],wall))nearby.emplace_back(d,i);
  }
  std::sort(nearby.begin(),nearby.end());
  for(auto [d,i]:nearby){
   if(lastNodes>=limit)break;
   f.nodes[i]=wall;++lastNodes;
  }
  // Do not fill in distant trees on exit after a bounded observation.
  visitLast=useDrf||forceArea?0:wall;
  dirty=true;cancel();
 }
 void suspend(){cancel();hadFrame=false;} // loading/disconnect is not a completed visit
 void disconnect(){suspend();context.reset();visitLast=0;}
 void enter(Context c){
  if(context&&*context==c)return;
  if(context&&infer&&visitLast&&(context->name!=c.name||context->map!=c.map)){
   auto& farm=farms[{context->name,context->map}];
   if(visitLast>farm.inferred){farm.inferred=visitLast;dirty=true;}
  }
  cancel();visitLast=0;lastLoot=lastNodes=0;hadFrame=false;context=c;
  if(characters.try_emplace(c.name).second)dirty=true;
 }
 int nearest(Vec p)const{
  if(!context)return -1;
  auto it=points.find(context->map); if(it==points.end())return -1;
  float best=radius;int n=-1;for(int i=0;i<(int)it->second.size();i++){float d=distance(p,it->second[i]);if(d<=best){best=d;n=i;}}return n;
 }
 void frame(double mono,Time wall,Vec pos,bool interaction,bool eligible){
  bool gap=hadFrame&&(mono-lastFrame>0.5||mono<lastFrame);lastFrame=mono;hadFrame=true;
  if(gap||!context||!eligible||!count(context->map)||!characters[context->name].watch){cancel();return;}
  auto& c=characters[context->name]; auto& f=farms[{context->name,context->map}];
  if(pending){
   const double duration=seconds/(c.quick?1.5:1.0);
   bool moved=distance(pos,start)>0.45f||nearest(pos)!=*pending;
   if(useDrf){
    // Wait for the other strikes in this interaction. No drop means no timer.
    bool settled=logs&&(moved||interaction||(mono-started>=duration&&mono-lastDrop>=.65));
    if(settled||mono-started>=seconds+3.0){
     if(logs)complete(wall);
     else {lastLoot=lastNodes=0;cancel();}
    }else if(moved&&mono-started<duration&&!logs)cancel();
    if(!interaction||pending)return;
   }else{
    if(moved)cancel();
    else if(mono-started>=duration)complete(wall);
    return;
   }
  }
  if(interaction){int n=nearest(pos);if(n>=0&&(!f.nodes[n]||wall-f.nodes[n]>=cooldown)){pending=n;start=pos;started=mono;forceArea=c.reaping;}}
 }
 Time remaining(Time last,Time now)const{return last?std::clamp<Time>(last+cooldown-now,0,cooldown):0;}
 std::optional<Time> readyStamp(const Farm& f,unsigned map,Time now)const{if(!count(map))return {};Time latest=0;for(int i=0;i<count(map);++i){Time last=std::max(f.nodes[i],f.inferred);if(!last||remaining(last,now))return {};latest=std::max(latest,last);}return latest;}
};
}
