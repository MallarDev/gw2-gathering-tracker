#pragma once
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include "loot.hpp"

namespace gt {
// One stream per game process. Only the worker reads credentials. The render
// thread drains a bounded queue and owns all tracker and ImGui state.
class Drf {
 struct Handle {
  HINTERNET h;
  ~Handle(){if(h)WinHttpCloseHandle(h);}
 };
 std::thread worker;
 std::mutex lock;
 std::condition_variable wake;
 std::atomic<bool> stopping{false};
 HINTERNET active=nullptr;
 std::vector<WoodDrop> queue;
 std::atomic<const char*> status{"Timer only (GW2_GT_DRF_TOKEN unset)"};

 void connect(const std::string& auth){
  status="DRF: connecting";
  Handle session{WinHttpOpen(L"GatheringTracker/0.4",WINHTTP_ACCESS_TYPE_NO_PROXY,
                           WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
  if(!session.h||!WinHttpSetTimeouts(session.h,4000,4000,4000,5000))return;
  Handle server{WinHttpConnect(session.h,L"drf.rs",INTERNET_DEFAULT_HTTPS_PORT,0)};
  if(!server.h||stopping)return;
  Handle request{WinHttpOpenRequest(server.h,L"GET",L"/ws",nullptr,WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
  DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
  if(!request.h||!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects))||
     !WinHttpSetOption(request.h,WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET,nullptr,0)||
     !WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
     stopping||!WinHttpReceiveResponse(request.h,nullptr))return;
  DWORD code=0,size=sizeof(code);
  if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
       WINHTTP_HEADER_NAME_BY_INDEX,&code,&size,WINHTTP_NO_HEADER_INDEX)||code!=101)return;
  Handle socket{WinHttpWebSocketCompleteUpgrade(request.h,0)};
  if(!socket.h||stopping)return;
  WinHttpCloseHandle(request.h);request.h=nullptr;
  DWORD closeTimeout=1000;
  WinHttpSetOption(socket.h,WINHTTP_OPTION_WEB_SOCKET_CLOSE_TIMEOUT,&closeTimeout,sizeof(closeTimeout));
  if(WinHttpWebSocketSend(socket.h,WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
       const_cast<char*>(auth.data()),DWORD(auth.size()))!=NO_ERROR)return;
  {
   std::lock_guard<std::mutex> guard(lock);
   if(stopping)return;
   active=socket.h;
  }
  status="DRF: connected, waiting for data";
  char data[8192];std::string message;
  while(!stopping){
   DWORD bytes=0;WINHTTP_WEB_SOCKET_BUFFER_TYPE type{};
   if(WinHttpWebSocketReceive(socket.h,data,sizeof(data),&bytes,&type)!=NO_ERROR||
      type==WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE||message.size()+bytes>262144)break;
   if(type!=WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE&&type!=WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)break;
   message.append(data,bytes);
   if(type==WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE)continue;
   auto wood=parseDrop(message,monotonicSeconds());
   message.clear();
   if(wood){
    std::lock_guard<std::mutex> guard(lock);
    if(queue.size()<128)queue.push_back(std::move(*wood));
    status="DRF: received Elder Wood";
   }
  }
  std::lock_guard<std::mutex> guard(lock);
  active=nullptr;
 }
public:
 void start(){
  if(!GetEnvironmentVariableA("GW2_GT_DRF_TOKEN",nullptr,0))return;
  stopping=false;
  worker=std::thread([this]{
   char token[4096]{};
   DWORD length=GetEnvironmentVariableA("GW2_GT_DRF_TOKEN",token,sizeof(token));
   if(!length||length>=sizeof(token)){status="DRF: invalid token length";return;}
   std::string auth="Bearer ";auth.append(token,length);
   SecureZeroMemory(token,sizeof(token));
   while(!stopping){
    connect(auth);
    status="DRF: offline, retrying in 15s (check token / network)";
    std::unique_lock<std::mutex> guard(lock);
    wake.wait_for(guard,std::chrono::seconds(15),[this]{return stopping.load();});
   }
   SecureZeroMemory(auth.data(),auth.size());
  });
 }
 void stop(){
  stopping=true;
  {
   std::lock_guard<std::mutex> guard(lock);
   // Cancel a pending receive. Only the worker releases the handle, after
   // WinHttpWebSocketReceive returns, including on concurrent disconnect.
   if(active)WinHttpWebSocketClose(active,WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS,nullptr,0);
  }
  wake.notify_all();
  if(worker.joinable())worker.join();
 }
 bool enabled()const{return worker.joinable();}
 const char* info()const{return status.load();}
 std::vector<WoodDrop> drain(){
  std::vector<WoodDrop> out;
  std::lock_guard<std::mutex> guard(lock);out.swap(queue);return out;
 }
};
}
