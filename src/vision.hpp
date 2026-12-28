#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include "loot.hpp"

namespace gt {
struct Vision {
 Profile profile;
 std::filesystem::path file;
 int learning=0,quantity=12;
 double next=0;
 const char* status="No sample";
 void load(std::filesystem::path dir){
  file=dir/"elder-wood.txt";
  std::ifstream in(file);
  if(in&&profile.load(in))status="Elder Wood sample loaded";
 }
 // Copy only a small patch during calibration or a narrow loot strip
 // during a gather. Never keep references to a resizable back buffer.
 template<class Fn> bool read(void* chain,int x,int y,int w,int h,Fn action){
  using Microsoft::WRL::ComPtr;
  ComPtr<ID3D11Texture2D> buffer,stage;
  if(!chain||FAILED(static_cast<IDXGISwapChain*>(chain)->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))))return false;
  D3D11_TEXTURE2D_DESC desc{};buffer->GetDesc(&desc);
  int width=int(desc.Width),height=int(desc.Height);
  if(desc.SampleDesc.Count!=1||width>16384||height>16384)return false;
  if(desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM&&
     desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB&&desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)return false;
  if(x<0||y<0||x+w>width||y+h>height)return false;
  ComPtr<ID3D11Device> device;buffer->GetDevice(device.GetAddressOf());
  ComPtr<ID3D11DeviceContext> ctx;device->GetImmediateContext(ctx.GetAddressOf());
  desc.Width=w;desc.Height=h;desc.BindFlags=desc.MiscFlags=0;
  desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
  if(FAILED(device->CreateTexture2D(&desc,nullptr,stage.GetAddressOf())))return false;
  D3D11_BOX box{UINT(x),UINT(y),0,UINT(x+w),UINT(y+h),1};
  ctx->CopySubresourceRegion(stage.Get(),0,0,0,0,buffer.Get(),0,&box);
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if(FAILED(ctx->Map(stage.Get(),0,D3D11_MAP_READ,0,&mapped)))return false;
  action(Pixels{static_cast<const unsigned char*>(mapped.pData),w,h,int(mapped.RowPitch)},width,height);
  ctx->Unmap(stage.Get(),0);return true;
 }
 void learn(void* chain,int x,int y){
  Profile p=profile;bool accepted=false;
  if(!read(chain,x-12,y-8,24,16,[&](Pixels pixels,int w,int h){
   if(learning==1){
    p={w,h,x,sampleIcon(pixels,12,8),{}};
    accepted=p.calibrated();
   }else if(w==p.width&&h==p.height){
    auto l=sampleLabel(pixels,12,8,p.x-x,quantity);
    if(!valid(l))return;
    auto& a=p.labels;
    a.erase(std::remove_if(a.begin(),a.end(),[&](const Label& old){return old.quantity==quantity;}),a.end());
    if(a.size()<20){a.push_back(l);accepted=true;}
   }
  }))status="Capture failed (position or DX11 format)";
  else if(!accepted)status="Invalid sample - retry";
  else {
   profile=p;std::ofstream out(file);p.save(out);out.close();
   status=out?"Sample saved":"Sample active, save failed";
  }
  learning=0;
 }
 int scan(void* chain){
  auto& p=profile;if(!p.calibrated()){status="Learn the Elder Wood icon first";return -1;}
  int left=p.x-6,result=-1;
  for(auto& l:p.labels)left=std::min(left,std::max(0,p.x-l.dx-15));
  if(!read(chain,left,0,p.x+6-left,p.height,[&](Pixels pixels,int w,int h){
   if(w==p.width&&h==p.height)result=p.scan(pixels,p.x-left);
  })||result<0)status="Capture failed - check resolution / format";
  else status="Reading loot";
  return result;
 }
};
}
