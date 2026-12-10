#define NOMINMAX
#include <windows.h>
#include "Nexus.h"
#include "Mumble.h"
#include "imgui.h"
#include "tracker.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <cstring>
#include <cstdio>
using namespace gt;
namespace {
AddonAPI_t* api{}; NexusLinkData_t* nexus{}; Mumble::Data* mumble{}; Mumble::Identity* identity{};
Tracker tracker; std::filesystem::path path; std::atomic<bool> pressed{}; std::atomic<int> key{0x46}; bool saveError=false; bool suspended=false; double suspendedAt=0; unsigned lastTick=0; double lastTickAt=0; bool tickSeen=false;
Time wall(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
double mono(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
const char* mapName(unsigned m){return m==51?"Straits":"Malchor";}
void save(){
 if(!tracker.dirty)return; auto temp=path; temp+=L".tmp";
 std::ofstream f(temp,std::ios::trunc);f<<"settings "<<tracker.cooldown<<' '<<tracker.seconds<<' '<<tracker.radius<<' '<<tracker.infer<<' '<<key.load()<<'\n';
 for(auto& [n,c]:tracker.characters)f<<"char "<<std::quoted(n)<<' '<<c.watch<<' '<<c.quick<<'\n';
 for(auto& [m,ps]:tracker.points)for(auto p:ps)f<<"point "<<m<<' '<<std::setprecision(9)<<p.x<<' '<<p.y<<' '<<p.z<<'\n';
 for(auto& [k,v]:tracker.farms){f<<"farm "<<std::quoted(k.first)<<' '<<k.second<<' '<<v.inferred;for(auto t:v.nodes)f<<' '<<t;f<<'\n';}
 f.flush();bool ok=bool(f);f.close();if(ok&&MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){tracker.dirty=false;saveError=false;}else saveError=true;
}
void load(){std::ifstream f(path);std::string kind;while(f>>kind){
 if(kind=="settings"){int k;f>>tracker.cooldown>>tracker.seconds>>tracker.radius>>tracker.infer>>k;if(f)key=k;}
 else if(kind=="char"){std::string n;Character c; if(f>>std::quoted(n)>>c.watch>>c.quick)tracker.characters[n]=c;}
 else if(kind=="point"){unsigned m;Vec p;if(f>>m>>p.x>>p.y>>p.z&&count(m)&&(int)tracker.points[m].size()<count(m))tracker.points[m].push_back(p);}
 else if(kind=="farm"){Key k;Farm v;f>>std::quoted(k.first)>>k.second>>v.inferred;for(auto& t:v.nodes)f>>t;if(f&&count(k.second))tracker.farms[k]=v;}
 else {std::string rest;std::getline(f,rest);}}
 tracker.cooldown=std::clamp(tracker.cooldown,60,86400);tracker.seconds=std::clamp(tracker.seconds,0.5f,10.f);tracker.radius=std::clamp(tracker.radius,0.5f,10.f);
}
UINT wnd(HWND,UINT msg,WPARAM w,LPARAM l){if((msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&w==static_cast<WPARAM>(key.load())&&!(l&(1LL<<30)))pressed=true;return msg;}
std::string name(){if(!identity)return {};size_t n=0;while(n<sizeof(identity->Name)&&identity->Name[n])++n;return {identity->Name,n};}
Vec pos(){auto p=mumble->AvatarPosition;return {p.X,p.Y,p.Z};}
void timer(const std::string& n,unsigned m,Time now){
 auto it=tracker.farms.find({n,m});if(it==tracker.farms.end()){ImGui::TextUnformatted("Unknown");return;}
 auto& f=it->second; int ready=0,unknown=0;Time max=0;bool estimated=false;
 for(int i=0;i<count(m);i++){Time t=std::max(f.nodes[i],f.inferred);estimated|=f.inferred>f.nodes[i];if(!t)unknown++;else if(!tracker.remaining(t,now))ready++;max=std::max(max,tracker.remaining(t,now));}
 if(unknown&&max)ImGui::Text("%02lld:%02lld (%d/%d known)",(long long)(max/60),(long long)(max%60),count(m)-unknown,count(m));
 else if(unknown)ImGui::Text("%d/%d known",count(m)-unknown,count(m));
 else if(!max)ImGui::TextColored(ImVec4(.4f,.85f,.5f,1),"Ready%s",estimated?" ~":"");
 else ImGui::Text("%02lld:%02lld%s (%d/%d)",(long long)(max/60),(long long)(max%60),estimated?" ~":"",ready,count(m));
}
void render(){
 const auto now=wall(); const auto t=mono(); bool input=pressed.exchange(false);
 bool live=nexus&&mumble&&identity&&nexus->IsGameplay;
 if(mumble&&(!tickSeen||mumble->UITick!=lastTick)){lastTick=mumble->UITick;lastTickAt=t;tickSeen=true;}
 live=live&&tickSeen&&t-lastTickAt<2.0;
 std::string n=live?name():std::string(); unsigned m=live?mumble->Context.MapID:0;
 live=live&&!n.empty()&&m&&identity->MapID==m;
 if(!live){if(!suspended){suspended=true;suspendedAt=t;}tracker.suspend();if(t-suspendedAt>30)tracker.disconnect();}
 else {Context next{n,m,mumble->Context.InstanceID};if(suspended){input=false;if(tracker.context&&*tracker.context==next)tracker.visitLast=0;}if(!tracker.context||!(*tracker.context==next))input=false;suspended=false;tracker.enter(next);bool eligible=mumble->Context.IsGameFocused&&!mumble->Context.IsTextboxFocused&&!mumble->Context.IsMapOpen&&!mumble->Context.IsInCombat&&mumble->Context.MountIndex==Mumble::EMountIndex::None&&!ImGui::GetIO().WantCaptureKeyboard;tracker.frame(t,now,pos(),input,eligible);}
 ImGui::SetNextWindowSize(ImVec2(490,0),ImGuiCond_FirstUseEver);
 if(ImGui::Begin("Gathering Tracker")){
  if(ImGui::BeginCombo("Characters","Select characters")){for(auto& [ch,c]:tracker.characters){ImGui::PushID(ch.c_str());if(ImGui::Checkbox(ch.c_str(),&c.watch)){tracker.dirty=true;tracker.cancel();if(tracker.context&&tracker.context->name==ch&&!c.watch)tracker.visitLast=0;}ImGui::PopID();}ImGui::EndCombo();}
  if(ImGui::BeginTable("timers",3,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_RowBg)){
   ImGui::TableSetupColumn("Character");ImGui::TableSetupColumn("Straits");ImGui::TableSetupColumn("Malchor");ImGui::TableHeadersRow();
   for(auto& [ch,c]:tracker.characters)if(c.watch){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted(ch.c_str());ImGui::TableSetColumnIndex(1);timer(ch,51,now);ImGui::TableSetColumnIndex(2);timer(ch,65,now);}ImGui::EndTable();}
  if(tracker.pending)ImGui::TextUnformatted("Detecting gathering...");
  if(saveError)ImGui::TextUnformatted("Could not save data");
  if(ImGui::CollapsingHeader("Settings / calibration")){
   int minutes=tracker.cooldown/60;if(ImGui::SliderInt("Respawn (minutes)",&minutes,1,120)){tracker.cooldown=minutes*60;tracker.dirty=true;}
   if(ImGui::SliderFloat("Normal gathering (seconds)",&tracker.seconds,.5f,6.f))tracker.dirty=true;
   if(ImGui::SliderFloat("Node radius (meters)",&tracker.radius,.5f,8.f))tracker.dirty=true;
   if(ImGui::Checkbox("Estimate remaining nodes on map/character change",&tracker.infer))tracker.dirty=true;
   if(live){auto& c=tracker.characters[n];if(ImGui::Checkbox("Quickness / fast gathering (current character)",&c.quick)){tracker.cancel();tracker.dirty=true;}}
   int k=key.load();if(ImGui::InputInt("Interaction key (Windows VK; F=70)",&k)){key=std::clamp(k,1,255);tracker.dirty=true;}
   if(live&&count(m)){auto& ps=tracker.points[m];ImGui::Text("%s: %d/%d calibrated",mapName(m),(int)ps.size(),count(m));
    if((int)ps.size()<count(m)&&ImGui::Button("Record current tree position")){auto p=pos();bool duplicate=false;for(auto q:ps)if(distance(p,q)<1.f)duplicate=true;if(!duplicate){ps.push_back(p);tracker.dirty=true;}}
    if(!ps.empty()&&ImGui::Button("Undo last position")){int i=(int)ps.size()-1;ps.pop_back();for(auto& [k,f]:tracker.farms)if(k.second==m){f.nodes[i]=0;f.inferred=0;}tracker.cancel();tracker.dirty=true;}
   }
   if(live&&count(m)&&ImGui::Button("Clear current character/map timers")){tracker.farms.erase({n,m});tracker.visitLast=0;tracker.cancel();tracker.dirty=true;}
   ImGui::TextUnformatted("~ = inferred; Unknown = no observation yet.");
  }
 }ImGui::End();save();
}
void onLoad(AddonAPI_t* a){api=a;ImGui::SetCurrentContext((ImGuiContext*)a->ImguiContext);ImGui::SetAllocatorFunctions((void*(*)(size_t,void*))a->ImguiMalloc,(void(*)(void*,void*))a->ImguiFree);nexus=(NexusLinkData_t*)a->DataLink_Get(DL_NEXUS_LINK);mumble=(Mumble::Data*)a->DataLink_Get(DL_MUMBLE_LINK);identity=(Mumble::Identity*)a->DataLink_Get(DL_MUMBLE_LINK_IDENTITY);path=std::filesystem::u8path(a->Paths_GetAddonDirectory("gathering-tracker"));std::error_code ec;std::filesystem::create_directories(path,ec);path/="state.txt";load();a->WndProc_Register(wnd);a->GUI_Register(RT_Render,render);}
void onUnload(){api->WndProc_Deregister(wnd);api->GUI_Deregister(render);tracker.disconnect();save();}
}
extern "C" __declspec(dllexport) AddonDefinition_t* GetAddonDef(){static AddonDefinition_t d{};d.Signature=0x6B7A4E21;d.APIVersion=NEXUS_API_VERSION;d.Name="Gathering Tracker";d.Author="Gathering Tracker";d.Description="Estimated gathering cooldowns";d.Version.Major=0;d.Version.Minor=1;d.Load=onLoad;d.Unload=onUnload;d.Flags=AF_None;d.Provider=UP_None;return &d;}
