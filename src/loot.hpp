#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <istream>
#include <ostream>

namespace gt {
// Fixed-size patches from the loot column. RGB channel order is immaterial
// as long as calibration and detection use the same swap-chain format.
struct Pixels {
 const unsigned char* data;
 int width,height,stride;
 const unsigned char* at(int x,int y)const{return data+y*stride+x*4;}
};
using Icon=std::array<int,12*12*3>;
inline Icon sampleIcon(Pixels p,int x,int y){
 Icon a{};int i=0;
 for(int j=-6;j<6;++j)for(int k=-6;k<6;++k){
  auto pixel=p.at(x+k,y+j);
  for(int c=0;c<3;++c)a[i++]=pixel[c];
 }
 return a;
}
inline bool detailed(const Icon& a){
 int delta=0;
 for(size_t i=3;i<a.size();++i)delta+=std::abs(a[i]-a[i-3]);
 return delta>3500;
}
struct Label {
 int dx{},quantity{};
 std::array<int,24*16> mask{};
};
inline int bright(const unsigned char* pixel){
 return std::max({pixel[0],pixel[1],pixel[2]})>=172;
}
inline Label sampleLabel(Pixels p,int x,int y,int dx,int quantity){
 Label l{dx,quantity};int i=0;
 for(int j=-8;j<8;++j)for(int k=-12;k<12;++k)l.mask[i++]=bright(p.at(x+k,y+j));
 return l;
}
inline bool valid(const Label& l){
 int ink=std::count(l.mask.begin(),l.mask.end(),1);
 return ink>=14&&ink<=200&&l.quantity>=2&&l.quantity<=50&&l.dx>=18&&l.dx<=420;
}
struct Profile {
 int width{},height{},x{};
 Icon icon{};
 std::vector<Label> labels;
 bool calibrated()const{return width>=32&&width<=16384&&height>=32&&height<=16384&&x>=6&&x<=width-6&&detailed(icon);}
 void save(std::ostream& out)const{
  out<<width<<' '<<height<<' '<<x<<' '<<labels.size()<<'\n';
  for(int v:icon)out<<v<<' ';
  for(auto& l:labels){out<<'\n'<<l.dx<<' '<<l.quantity<<' ';for(int v:l.mask)out<<v<<' ';}
 }
 bool load(std::istream& in){
  Profile p;unsigned n;
  if(!(in>>p.width>>p.height>>p.x>>n)||n>20)return false;
  for(int& v:p.icon)if(!(in>>v)||v<0||v>255)return false;
  if(!p.calibrated())return false;
  p.labels.resize(n);
  for(auto& l:p.labels){
   if(!(in>>l.dx>>l.quantity))return false;
   for(int& v:l.mask)if(!(in>>v)||(v!=0&&v!=1))return false;
   if(!valid(l))return false;
  }
  *this=p;return true;
 }
 int quantityAt(Pixels p,int cx,int cy)const{
  int quantity=1;double best=.18;
  for(auto& l:labels){
   int ink=std::count(l.mask.begin(),l.mask.end(),1);
   for(int y=cy-3;y<=cy+3;++y)for(int x=cx-l.dx-3;x<=cx-l.dx+3;++x){
    if(x<12||x>p.width-12||y<8||y>p.height-8)continue;
    int diff=0,i=0;
    for(int j=-8;j<8;++j)for(int k=-12;k<12;++k)
     diff+=l.mask[i++]!=bright(p.at(x+k,y+j));
    double score=double(diff)/ink;
    if(score<best){best=score;quantity=l.quantity;}
   }
  }
  return quantity;
 }
 // Count simultaneous rows, never sum the same moving row across frames.
 int scan(Pixels p,int cx)const{
  int total=0;
  if(cx<6||cx>p.width-6)return 0;
  for(int y=6;y<=p.height-6;++y){
   int diff=0,i=0;
   for(int j=-6;j<6&&diff<=18*432;++j)for(int k=-6;k<6;++k){
    auto pixel=p.at(cx+k,y+j);
    for(int c=0;c<3;++c)diff+=std::abs(icon[i++]-pixel[c]);
   }
   if(diff<=18*432){total+=quantityAt(p,cx,y);y+=11;}
  }
  return total;
 }
};
}
