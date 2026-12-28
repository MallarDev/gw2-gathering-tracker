#include "tracker.hpp"
#include "state.hpp"
#include <sstream>
#include <cstdlib>
#include <iostream>
using namespace gt;
void check(bool v){if(!v){std::cerr<<"failed\n";std::exit(1);}}
void collect(Tracker& t,double start,Time w,Vec p,int frames){t.frame(start,w,p,true,true);for(int i=1;i<=frames;i++)t.frame(start+i*.1,w+(i/10),p,false,true);}
void sharedTests(){
 State base;base.characters["A"]={true,false};base.characters["B"]={true,false};base.points[51]={{0,0,0},{10,0,0}};
 State one=base,two=base;one.farms[{"A",51}].inferred=1000;two.farms[{"B",51}].inferred=1100;
 one.characters["A"].quick=true;two.settings.sound=false;
 State merged=merge(base,two,merge(base,one,base));
 check(merged.farms.size()==2&&merged.characters["A"].quick&&!merged.settings.sound);
 check(readyFarms(merged,4599).empty());
 auto ready=readyFarms(merged,4600);check(ready.size()==1&&ready.count({"A",51}));check(claimReady(merged,ready));check(!claimReady(merged,ready));
 check(claimReady(merged,readyFarms(merged,4700)));check(!claimReady(merged,readyFarms(merged,4700)));
 State stale=base;stale.settings.radius=4;State newer=merge(base,stale,merged);check(newer.notified==merged.notified&&newer.farms.size()==2);
 State left=merged,right=merged;left.farms[{"A",51}].nodes[0]=5000;right.farms[{"A",51}].nodes[1]=5100;
 State both=merge(merged,right,merge(merged,left,merged));check(both.farms[{"A",51}].nodes[0]==5000&&both.farms[{"A",51}].nodes[1]==5100);
 State clear=merged;clear.farms.erase({"A",51});State cleared=merge(merged,clear,both);check(!cleared.farms.count({"A",51})&&!cleared.notified.count({"A",51})&&cleared.farms.count({"B",51}));
 State partial=base;partial.farms[{"A",51}].nodes[0]=1000;check(readyFarms(partial,10000).empty());
 std::stringstream stream;writeState(stream,merged);State restored;check(readState(stream,restored)&&restored==merged);
 std::istringstream legacy("settings 3600 2.8 3 1 70\nchar \"A\" 1 0\nfarm \"A\" 51 1000 0 0 0 0 0\n");check(readState(legacy,restored)&&restored.settings.sound&&restored.notified.empty());
 std::istringstream corrupt("settings bad");check(!readState(corrupt,restored));
}
void lootTests(){
 auto drop=parseDrop(R"({"kind":"data","payload":{"character":"A","drop":{"items":{"19722":3,"123":20}}}})",1);
 check(drop&&drop->amount==3&&drop->character=="A");
 check(!parseDrop("bad",1));
 check(!parseDrop(R"({"kind":"session_update","payload":{"character":"A","drop":{"items":{"19722":3}}}})",1));
 check(!parseDrop(R"({"kind":"data","payload":{"drop":{"items":{"19722":3}}}})",1));
 check(!parseDrop(R"({"kind":"data","payload":{"character":"A","drop":{"items":{"19722":-1}}}})",1));
 check(!parseDrop(R"({"kind":"data","payload":{"character":"A","drop":{"items":{"19722":99999}}}})",1));
 check(!parseDrop(R"({"kind":"data","payload":{"character":"A","drop":{"items":{"19721":12}}}})",1));
 Tracker t;t.useDrf=true;t.enter({"A",65,1});t.characters["A"]={true,false,false};
 t.points[65]={{0,0,0},{20,0,0},{10,0,0},{24,0,0},{-22,0,0}};
 t.frame(0,1000,{},true,true);
 t.observe({"B",15,0},{},1000);t.observe({"A",15,-1},{},1000);t.observe({"A",15,7},{},1000);
 check(emptyFarm(t.farms[{"A",65}]));
 t.frame(1,1001,{},false,false);t.observe(*drop,{},1001);
 t.frame(2.3,1002,{},false,false);t.observe({"A",3,2.3},{},1002);
 auto& f=t.farms[{"A",65}];
 check(t.lastLoot==6&&t.lastNodes==2&&f.nodes[0]&&f.nodes[2]&&!f.nodes[1]);
 t.enter({"B",65,1});check(!f.inferred);
 t.useDrf=false;t.characters["B"]={true,false,true};
 collect(t,10,1000,{},30);
 auto& b=t.farms[{"B",65}];
 check(t.lastNodes==4&&b.nodes[4]&&!b.nodes[3]);
 t.enter({"C",65,1});check(!b.inferred);
 t.useDrf=true;t.characters["C"]={true,true,false};
 t.frame(20,1000,{},true,true);t.suspend();t.observe({"C",15,20.1},{},1000);
 check(emptyFarm(t.farms[{"C",65}]));
 t.enter({"D",65,1});t.characters["D"]={true,false,false};
 t.frame(21,1001,{},false,false);t.observe({"C",15,21},{},1001);
 t.frame(24.3,1004,{},false,false);t.observe({"D",12,24.3},{},1004);
 check(t.lastLoot==12&&t.lastNodes==4&&!t.farms[{"D",65}].nodes[3]);
 // Three DRF frames at +0, +1, +3 seconds, no interaction key or focus.
 for(unsigned map:{51u,65u})for(int calibrated:{0,1,count(map)}){
  Tracker r;r.useDrf=true;r.enter({"Test",map,1});r.characters["Test"].watch=true;
  for(int i=0;i<calibrated;++i)r.points[map].push_back({float(i*4),0,0});
  Key key{"Test",map};
  for(int i:{0,1,3}){
   r.frame(100+i,2000+i,{},false,false);
   r.observe({"Test",i==3?4:5,double(100+i)},{},2000+i);
  }
  check(r.lastLoot==14&&r.lastNodes==count(map));
  check(r.readyStamp(r.farms[key],map,5603)==2003);
  check(!r.readyStamp(r.farms[key],map,5602));
  r.suspend();r.enter({"Alt",map,1});
  check(r.readyStamp(r.farms[key],map,5603)==2003);
 }
 Tracker u;u.useDrf=true;u.enter({"Test",65,1});u.characters["Test"].watch=true;
 u.frame(1,1000,{},false,false);u.observe({"Test",3,1},{},1000);
 u.frame(6,1005,{},false,false);u.observe({"Test",11,6},{},1005);
 check(emptyFarm(u.farms[{"Test",65}]));
 u.points[65]={{100,0,0}};
 u.frame(11,1010,{},false,false);u.observe({"Test",14,11},{},1010);
 check(emptyFarm(u.farms[{"Test",65}]));
 State legacy;std::istringstream old("settings 3600 2.8 3 1 70\nchar \"A\" 1 0 1 1\n");
 check(readState(old,legacy)&&legacy.characters["A"].reaping);
 State st;st.characters=t.characters;std::stringstream stream;writeState(stream,st);
 State out;check(readState(stream,out)&&st==out);
 State first=st,second=st;first.characters["A"].reaping=true;second.characters["A"].quick=true;
 auto merged=merge(st,first,second);
 check(merged.characters["A"].reaping&&merged.characters["A"].quick);
}
int main(){lootTests();sharedTests();Tracker t;t.enter({"A",51,1});t.characters["A"].watch=true;t.points[51]={{0,0,0},{10,0,0}};collect(t,0,1000,{0,0,0},30);check(t.farms[{"A",51}].nodes[0]==1002);t.enter({"A",65,2});check(t.farms[{"A",51}].inferred==1002);t.enter({"A",51,3});check(t.remaining(t.farms[{"A",51}].nodes[0],1102)==3500);t.characters["A"].quick=true;collect(t,4,1100,{10,0,0},20);check(t.farms[{"A",51}].nodes[1]==1101);t.disconnect();check(t.farms[{"A",51}].inferred==1002);t.enter({"B",51,3});t.characters["B"].watch=true;t.frame(8,1200,{0,0,0},true,true);t.frame(8.1,1200,{1,0,0},false,true);check(!t.pending);t.enter({"A",51,3});check(!t.farms[{"B",51}].inferred);t.frame(10,1200,{0,0,0},true,true);check(!t.pending);t.enter({"B",51,3});t.frame(20,1300,{0,0,0},true,true);t.suspend();check(!t.pending);check(t.remaining(1000,4600)==0);std::cout<<"All tracker tests passed\n";}
