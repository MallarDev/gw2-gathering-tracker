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
#include "loot.hpp"
void lootTests(){
 constexpr int stride=400;
 unsigned char rgb[100*stride]{};
 Pixels p{rgb,96,100,stride};
 auto stamp=[&](int y){
  for(int j=-6;j<6;++j)for(int k=-6;k<6;++k)
   for(int c=0;c<3;++c)rgb[(y+j)*stride+4*(80+k)+c]=((k+j)%2)?200:20;
 };
 stamp(30);
 Profile profile{96,100,80,sampleIcon(p,80,30),{}};
 check(profile.calibrated()&&profile.scan(p,80)==1);
 for(int y=25;y<35;++y)for(int x=19;x<23;++x)rgb[y*stride+4*x]=255;
 profile.labels.push_back(sampleLabel(p,21,30,59,12));
 check(profile.scan(p,80)==12);
 stamp(60);check(profile.scan(p,80)==13);
 std::stringstream ss;profile.save(ss);Profile copy;check(copy.load(ss)&&copy.scan(p,80)==13);
 std::fill_n(rgb,sizeof(rgb),0);check(copy.scan(p,80)==0);
 std::istringstream bad("100 100 10 9999");check(!copy.load(bad));
 Tracker t;t.enter({"A",65,1});t.characters["A"]={true,false,true,false};
 t.points[65]={{0,0,0},{20,0,0},{10,0,0},{24,0,0},{-22,0,0}};
 auto attempt=[&](int total){
  t.frame(0,1000,{},true,true);t.observe(1);
  for(int i=1;i<=45;++i){t.frame(i*.1,1000+i/10,{},false,true);t.observe(total);}
  check(!t.pending);
  t.suspend();
 };
 attempt(1);check(emptyFarm(t.farms[{"A",65}]));
 attempt(7);auto& f=t.farms[{"A",65}];
 check(t.lastLoot==6&&t.lastNodes==2&&f.nodes[0]&&f.nodes[2]&&!f.nodes[1]);
 t.enter({"B",65,1});check(!f.inferred);
 t.characters["B"]={true,false,false,true};
 collect(t,10,1000,{},30);
 auto& b=t.farms[{"B",65}];
 check(t.lastNodes==4&&b.nodes[4]&&!b.nodes[3]);
 t.enter({"C",65,1});check(!b.inferred);
 t.characters["C"]={true,true,true,false};
 t.frame(20,1000,{},true,true);t.observe(0);t.observe(15);t.suspend();
 check(emptyFarm(t.farms[{"C",65}]));
 State st;st.characters=t.characters;std::stringstream stream;writeState(stream,st);
 State out;check(readState(stream,out)&&st==out);
 State first=st,second=st;first.characters["A"].reaping=true;second.characters["A"].visual=false;
 auto merged=merge(st,first,second);
 check(merged.characters["A"].reaping&&!merged.characters["A"].visual);
}
int main(){lootTests();sharedTests();Tracker t;t.enter({"A",51,1});t.characters["A"].watch=true;t.points[51]={{0,0,0},{10,0,0}};collect(t,0,1000,{0,0,0},30);check(t.farms[{"A",51}].nodes[0]==1002);t.enter({"A",65,2});check(t.farms[{"A",51}].inferred==1002);t.enter({"A",51,3});check(t.remaining(t.farms[{"A",51}].nodes[0],1102)==3500);t.characters["A"].quick=true;collect(t,4,1100,{10,0,0},20);check(t.farms[{"A",51}].nodes[1]==1101);t.disconnect();check(t.farms[{"A",51}].inferred==1002);t.enter({"B",51,3});t.characters["B"].watch=true;t.frame(8,1200,{0,0,0},true,true);t.frame(8.1,1200,{1,0,0},false,true);check(!t.pending);t.enter({"A",51,3});check(!t.farms[{"B",51}].inferred);t.frame(10,1200,{0,0,0},true,true);check(!t.pending);t.enter({"B",51,3});t.frame(20,1300,{0,0,0},true,true);t.suspend();check(!t.pending);check(t.remaining(1000,4600)==0);std::cout<<"All tracker tests passed\n";}
