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
int main(){sharedTests();Tracker t;t.enter({"A",51,1});t.characters["A"].watch=true;t.points[51]={{0,0,0},{10,0,0}};collect(t,0,1000,{0,0,0},30);check(t.farms[{"A",51}].nodes[0]==1002);t.enter({"A",65,2});check(t.farms[{"A",51}].inferred==1002);t.enter({"A",51,3});check(t.remaining(t.farms[{"A",51}].nodes[0],1102)==3500);t.characters["A"].quick=true;collect(t,4,1100,{10,0,0},20);check(t.farms[{"A",51}].nodes[1]==1101);t.disconnect();check(t.farms[{"A",51}].inferred==1002);t.enter({"B",51,3});t.characters["B"].watch=true;t.frame(8,1200,{0,0,0},true,true);t.frame(8.1,1200,{1,0,0},false,true);check(!t.pending);t.enter({"A",51,3});check(!t.farms[{"B",51}].inferred);t.frame(10,1200,{0,0,0},true,true);check(!t.pending);t.enter({"B",51,3});t.frame(20,1300,{0,0,0},true,true);t.suspend();check(!t.pending);check(t.remaining(1000,4600)==0);std::cout<<"All tracker tests passed\n";}
