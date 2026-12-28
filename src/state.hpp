#pragma once
#include "tracker.hpp"
#include <iomanip>
#include <istream>
#include <ostream>
#include <set>
#include <sstream>

namespace gt {
// Only persistent values. Never copy an active gathering attempt to another client.
struct Settings {
 int cooldown=3600; float seconds=2.8f,radius=3.f; bool infer=true; int key=70; bool sound=true;
 bool operator==(const Settings& b)const{return cooldown==b.cooldown&&seconds==b.seconds&&radius==b.radius&&infer==b.infer&&key==b.key&&sound==b.sound;}
};
struct State {
 Settings settings;
 std::map<std::string,Character> characters;
 std::map<unsigned,std::vector<Vec>> points;
 std::map<Key,Farm> farms;
 std::map<Key,Time> notified;
 bool operator==(const State& b)const{return settings==b.settings&&characters==b.characters&&points==b.points&&farms==b.farms&&notified==b.notified;}
};
inline bool emptyFarm(const Farm& f){return !f.inferred&&std::all_of(f.nodes.begin(),f.nodes.end(),[](Time x){return !x;});}
template<typename T> void field(T& remote,const T& base,const T& local){if(!(base==local))remote=local;}
template<typename K,typename V> void mergeMap(std::map<K,V>& remote,const std::map<K,V>& base,const std::map<K,V>& local){
 for(const auto& [k,v]:base)if(!local.count(k))remote.erase(k);
 for(const auto& [k,v]:local){auto it=base.find(k);if(it==base.end()||!(it->second==v))remote[k]=v;}
}
// Merge only locally changed fields, preserving changes by other processes.
inline State merge(const State& base,const State& local,State remote){
 auto& r=remote.settings; const auto& b=base.settings; const auto& l=local.settings;
 field(r.cooldown,b.cooldown,l.cooldown);field(r.seconds,b.seconds,l.seconds);field(r.radius,b.radius,l.radius);
 field(r.infer,b.infer,l.infer);field(r.key,b.key,l.key);field(r.sound,b.sound,l.sound);
 for(const auto& [n,c]:local.characters){
  auto it=base.characters.find(n); Character old=it==base.characters.end()?Character{}:it->second;
  auto& dest=remote.characters[n];field(dest.watch,old.watch,c.watch);field(dest.quick,old.quick,c.quick);
  field(dest.visual,old.visual,c.visual);field(dest.reaping,old.reaping,c.reaping);
 }
 mergeMap(remote.points,base.points,local.points);
 for(const auto& [k,f]:base.farms)if(!local.farms.count(k)){remote.farms.erase(k);remote.notified.erase(k);}
 for(const auto& [k,f]:local.farms){
  auto it=base.farms.find(k); Farm old=it==base.farms.end()?Farm{}:it->second;
  if(f==old)continue;
  // Do not apply detections from an obsolete calibration.
  auto bp=base.points.find(k.second);auto lp=local.points.find(k.second);auto rp=remote.points.find(k.second);
  const std::vector<Vec> none;const auto& before=bp==base.points.end()?none:bp->second;
  const auto& here=lp==local.points.end()?none:lp->second;const auto& there=rp==remote.points.end()?none:rp->second;
  if(before==here&&!(here==there))continue;
  auto& dest=remote.farms[k];
  for(size_t i=0;i<f.nodes.size();++i)if(f.nodes[i]!=old.nodes[i])dest.nodes[i]=f.nodes[i]?std::max(dest.nodes[i],f.nodes[i]):0;
  if(f.inferred!=old.inferred)dest.inferred=f.inferred?std::max(dest.inferred,f.inferred):0;
  if(emptyFarm(dest)){remote.farms.erase(k);remote.notified.erase(k);}
 }
 // Claims are made after the merge, under the same file lock, not from a stale snapshot.
 return remote;
}
inline std::map<Key,Time> readyFarms(const State& s,Time now){
 std::map<Key,Time> ready;Tracker tracker;tracker.cooldown=s.settings.cooldown;
 for(const auto& [k,f]:s.farms){auto c=s.characters.find(k.first);if(c==s.characters.end()||!c->second.watch)continue;
  if(auto stamp=tracker.readyStamp(f,k.second,now))ready.emplace(k,*stamp);
 }return ready;
}
inline bool claimReady(State& s,const std::map<Key,Time>& ready){
 bool newReady=false;for(const auto& [k,stamp]:ready){auto it=s.notified.find(k);
  if(it==s.notified.end()||it->second!=stamp){s.notified[k]=stamp;newReady=true;}
 }return newReady;
}
inline void writeState(std::ostream& f,const State& s){
 const auto& a=s.settings;
 f<<"settings "<<a.cooldown<<' '<<a.seconds<<' '<<a.radius<<' '<<a.infer<<' '<<a.key<<'\n';
 f<<"sound "<<a.sound<<'\n';
 for(const auto& [n,c]:s.characters)f<<"char "<<std::quoted(n)<<' '<<c.watch<<' '<<c.quick<<' '<<c.visual<<' '<<c.reaping<<'\n';
 for(const auto& [m,ps]:s.points)for(auto p:ps)f<<"point "<<m<<' '<<std::setprecision(9)<<p.x<<' '<<p.y<<' '<<p.z<<'\n';
 for(const auto& [k,v]:s.farms){f<<"farm "<<std::quoted(k.first)<<' '<<k.second<<' '<<v.inferred;for(auto t:v.nodes)f<<' '<<t;f<<'\n';}
 for(const auto& [k,v]:s.notified)f<<"notified "<<std::quoted(k.first)<<' '<<k.second<<' '<<v<<'\n';
}
inline bool readState(std::istream& f,State& s){
 State out;std::string line;bool settingsSeen=false;
 while(std::getline(f,line)){std::istringstream in(line);std::string kind;if(!(in>>kind))continue;
  if(kind=="settings"){auto& a=out.settings;if(!(in>>a.cooldown>>a.seconds>>a.radius>>a.infer>>a.key))return false;settingsSeen=true;}
  else if(kind=="sound"){if(!(in>>out.settings.sound))return false;}
  else if(kind=="char"){std::string n;Character c;if(!(in>>std::quoted(n)>>c.watch>>c.quick)||n.empty())return false;in>>std::ws;if(!in.eof()&&!(in>>c.visual>>c.reaping))return false;out.characters[n]=c;}
  else if(kind=="point"){unsigned m;Vec p;if(!(in>>m>>p.x>>p.y>>p.z)||!count(m)||!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return false;auto& v=out.points[m];if(v.size()>=static_cast<size_t>(count(m)))return false;v.push_back(p);}
  else if(kind=="farm"){Key k;Farm v;if(!(in>>std::quoted(k.first)>>k.second>>v.inferred)||!count(k.second)||v.inferred<0)return false;for(auto& x:v.nodes)if(!(in>>x)||x<0)return false;if(!emptyFarm(v))out.farms[k]=v;}
  else if(kind=="notified"){Key k;Time stamp;if(!(in>>std::quoted(k.first)>>k.second>>stamp)||!count(k.second)||stamp<=0)return false;out.notified[k]=stamp;}
  // Unknown lines are reserved for future versions.
 }
 if(f.bad()||!settingsSeen)return false;
 auto& a=out.settings;a.cooldown=std::clamp(a.cooldown,60,86400);a.seconds=std::clamp(a.seconds,0.5f,10.f);a.radius=std::clamp(a.radius,0.5f,10.f);a.key=std::clamp(a.key,1,255);
 s=std::move(out);return true;
}
}
