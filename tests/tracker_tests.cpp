#include "tracker.hpp"
#include <cstdlib>
#include <iostream>
using namespace gt;
void check(bool v){if(!v){std::cerr<<"failed\n";std::exit(1);}}
void collect(Tracker& t,double start,Time w,Vec p,int frames){t.frame(start,w,p,true,true);for(int i=1;i<=frames;i++)t.frame(start+i*.1,w+(i/10),p,false,true);}
int main(){Tracker t;t.enter({"A",51,1});t.characters["A"].watch=true;t.points[51]={{0,0,0},{10,0,0}};collect(t,0,1000,{0,0,0},30);check(t.farms[{"A",51}].nodes[0]==1002);t.enter({"A",65,2});check(t.farms[{"A",51}].inferred==1002);t.enter({"A",51,3});check(t.remaining(t.farms[{"A",51}].nodes[0],1102)==3500);t.characters["A"].quick=true;collect(t,4,1100,{10,0,0},20);check(t.farms[{"A",51}].nodes[1]==1101);t.disconnect();check(t.farms[{"A",51}].inferred==1002);t.enter({"B",51,3});t.characters["B"].watch=true;t.frame(8,1200,{0,0,0},true,true);t.frame(8.1,1200,{1,0,0},false,true);check(!t.pending);t.enter({"A",51,3});check(!t.farms[{"B",51}].inferred);t.frame(10,1200,{0,0,0},true,true);check(!t.pending);t.enter({"B",51,3});t.frame(20,1300,{0,0,0},true,true);t.suspend();check(!t.pending);check(t.remaining(1000,4600)==0);std::cout<<"All tracker tests passed\n";}
