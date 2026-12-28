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
 double lastDrop=0,firstDrop=0,liveSince=0;
 unsigned credited=0;
 bool mapEstimate=false;
 const char* drfResult="";
 void cancel(){pending.reset();logs=0;credited=0;mapEstimate=false;}
 // DRF reports individual strikes, including interactions that bypass WndProc.
 // Commit incrementally, so switching characters after the last hit loses nothing.
 void observe(const WoodDrop& drop,Vec pos,Time wall){
  if(!useDrf||!context||!hadFrame)return;
  if(drop.character!=context->name){drfResult="Ignored: different character";return;}
  const unsigned m=context->map;
  if(!count(m)){drfResult="Ignored: outside Straits / Malchor";return;}
  auto& c=characters.at(context->name);
  if(!c.watch){drfResult="Ignored: character not monitored";return;}
  if(drop.received<liveSince||drop.received>lastFrame+.1||lastFrame-drop.received>2.0||
     (logs&&drop.received<lastDrop)){
   drfResult="Ignored: stale drop";return;
  }
  if(drop.amount<=0||drop.amount>30){drfResult="Ignored: unusual quantity";return;}
  if(!logs||drop.received-lastDrop>3.0||drop.received-firstDrop>6.0||distance(start,pos)>5.f){
   cancel();start=pos;firstDrop=drop.received;lastNodes=0;
  }
  logs=std::min(1000,logs+drop.amount);lastDrop=drop.received;lastLoot=logs;
  const auto it=points.find(m);
  const std::vector<Vec> none;
  const auto& ps=it==points.end()?none:it->second;
  auto& f=farms[{context->name,m}];
  const int total=count(m);
  // 5+5+4 logs is compatible with five trees and a missing Elder Wood strike.
  const bool burst=logs>=6;
  const int limit=c.reaping?total:(burst?std::min(total,(logs+1)/3):1);
  const float range=(burst||c.reaping)?22.86f:radius;
  std::vector<std::pair<float,int>> nearby;
  for(int i=0;i<int(ps.size());++i){
   float d=distance(start,ps[i]);
   if(d<=range)nearby.emplace_back(d,i);
  }
  if(!ps.empty()&&nearby.empty()){drfResult="Ignored: outside calibrated area";return;}
  // Without complete calibration only infer a route for a full Reaping yield.
  // Never attribute an isolated log or a large inventory transfer to the route.
  if(int(ps.size())<total&&nearby.size()==ps.size()&&logs>=3*total-1&&logs<=3*total+3){
   if(!mapEstimate&&remaining(f.inferred,wall)){drfResult="Ignored: route on cooldown";return;}
   mapEstimate=true;f.inferred=wall;lastNodes=total;dirty=true;
   drfResult="Estimated full route from DRF (~)";return;
  }
  if(ps.empty()){drfResult="No calibration: waiting for full Reaping yield";return;}
  if(mapEstimate)return;
  std::sort(nearby.begin(),nearby.end());
  int selected=0;
  for(auto [d,i]:nearby){
   if(selected>=limit)break;
   if(!(credited&(1u<<i))&&remaining(std::max(f.nodes[i],f.inferred),wall)){
    if(!burst&&!c.reaping)break;
    continue;
   }
   ++selected;credited|=1u<<i;f.nodes[i]=wall;dirty=true;
  }
  lastNodes=selected;
  drfResult=selected?"DRF timer recorded":"Ignored: tree on cooldown";
 }
 void complete(Time wall){
  auto& f=farms[{context->name,context->map}];
  lastLoot=0;
  lastNodes=1;
  f.nodes[*pending]=wall;
  // Manual mode trusts the equipped tool when the user selects it.
  int limit=forceArea?count(context->map):1;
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
  cancel();visitLast=0;lastLoot=lastNodes=0;drfResult="";hadFrame=false;context=c;
  if(characters.try_emplace(c.name).second)dirty=true;
 }
 int nearest(Vec p)const{
  if(!context)return -1;
  auto it=points.find(context->map); if(it==points.end())return -1;
  float best=radius;int n=-1;for(int i=0;i<(int)it->second.size();i++){float d=distance(p,it->second[i]);if(d<=best){best=d;n=i;}}return n;
 }
 void frame(double mono,Time wall,Vec pos,bool interaction,bool eligible){
  if(!hadFrame)liveSince=mono;
  if(useDrf){
   lastFrame=mono;hadFrame=true;
   return;
  }
  bool gap=hadFrame&&(mono-lastFrame>0.5||mono<lastFrame);lastFrame=mono;hadFrame=true;
  if(gap||!context||!eligible||!count(context->map)||!characters[context->name].watch){cancel();return;}
  auto& c=characters[context->name]; auto& f=farms[{context->name,context->map}];
  if(pending){
   const double duration=seconds/(c.quick?1.5:1.0);
   bool moved=distance(pos,start)>0.45f||nearest(pos)!=*pending;
   if(moved)cancel();
   else if(mono-started>=duration)complete(wall);
   return;
  }
  if(interaction){int n=nearest(pos);if(n>=0&&(!f.nodes[n]||wall-f.nodes[n]>=cooldown)){pending=n;start=pos;started=mono;forceArea=c.reaping;}}
 }
 Time remaining(Time last,Time now)const{return last?std::clamp<Time>(last+cooldown-now,0,cooldown):0;}
 std::optional<Time> readyStamp(const Farm& f,unsigned map,Time now)const{if(!count(map))return {};Time latest=0;for(int i=0;i<count(map);++i){Time last=std::max(f.nodes[i],f.inferred);if(!last||remaining(last,now))return {};latest=std::max(latest,last);}return latest;}
};
}
