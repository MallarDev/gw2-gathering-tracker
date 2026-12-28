#define NOMINMAX
#include <windows.h>
#include "Nexus.h"
#include "Mumble.h"
#include "imgui.h"
#include "tracker.hpp"
#include "state.hpp"
#include "icons.hpp"
#include "vision.hpp"
#include <mmsystem.h>
#include <system_error>
#include <utility>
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
Vision vision;Tracker tracker; std::filesystem::path path;
State baseline; bool initialized=false, sound=true, visible=false, wasVisible=false, shortcutAdded=false;
std::atomic<unsigned> toggleRequests{0}; std::map<Key,Time> lastReady;
double nextSync=0, lastUiFrame=-100; bool uiCapturesKeyboard=false;
const char* shortcutId="GT_SHORTCUT"; const char* toggleId="GT_TOGGLE";
std::vector<unsigned char> wave; bool soundPlayed=false;
 std::atomic<bool> pressed{},samplePressed{}; std::atomic<int> key{0x46}; bool saveError=false; bool suspended=false; double suspendedAt=0; unsigned lastTick=0; double lastTickAt=0; bool tickSeen=false;
Time wall(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
double mono(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
const char* mapName(unsigned m){return m==51?"Straits":"Malchor";}
// Stable lock file: never rename or delete it. Non-blocking byte-range lock,
// released by the OS when a client exits. All writers read/merge/write under it.
struct FileLock{
 HANDLE handle=INVALID_HANDLE_VALUE; OVERLAPPED ov{}; bool locked=false;
 explicit FileLock(const std::filesystem::path& p){
  handle=CreateFileW(p.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(handle!=INVALID_HANDLE_VALUE)locked=LockFileEx(handle,LOCKFILE_EXCLUSIVE_LOCK|LOCKFILE_FAIL_IMMEDIATELY,0,1,0,&ov)!=FALSE;
 }
 ~FileLock(){if(locked)UnlockFileEx(handle,0,1,0,&ov);if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
};
State snapshot(){
 State s;s.settings={tracker.cooldown,tracker.seconds,tracker.radius,tracker.infer,key.load(),sound};
 s.characters=tracker.characters;s.points=tracker.points;
 for(const auto& [k,f]:tracker.farms)if(!emptyFarm(f))s.farms.emplace(k,f);
 s.notified=baseline.notified;return s;
}
void apply(const State& s){
 if(!(tracker.points==s.points)){tracker.cancel();tracker.visitLast=0;}
 if(tracker.context){auto n=tracker.context->name;auto it=s.characters.find(n);if(it==s.characters.end()||!it->second.watch){tracker.cancel();tracker.visitLast=0;}else if(tracker.characters.count(n)&&!(tracker.characters.at(n)==it->second))tracker.cancel();}
 tracker.cooldown=s.settings.cooldown;tracker.seconds=s.settings.seconds;tracker.radius=s.settings.radius;tracker.infer=s.settings.infer;key=s.settings.key;sound=s.settings.sound;
 tracker.characters=s.characters;tracker.points=s.points;tracker.farms=s.farms;tracker.dirty=false;
}
bool readDisk(State& s){
 std::error_code ec;bool exists=std::filesystem::exists(path,ec);if(ec)return false;if(!exists){s=State{};return !initialized;}
 std::ifstream in(path);return in&&readState(in,s);
}
bool writeDisk(const State& s){
 auto temp=path;temp+=L".tmp";
 std::ofstream f(temp,std::ios::trunc);if(!f)return false;writeState(f,s);f.flush();f.close();
 return bool(f)&&MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
void prepareSound(){
 // A soft two-note chime, 16-bit mono PCM at 22050 Hz.
 constexpr unsigned rate=22050,samples=rate*32/100;
 auto add=[&](const char* s){while(*s)wave.push_back(static_cast<unsigned char>(*s++));};
 auto le=[&](unsigned n,int size){for(int i=0;i<size;++i)wave.push_back(static_cast<unsigned char>(n>>(8*i)));};
 wave.clear();wave.reserve(44+samples*2);
 add("RIFF");le(36+samples*2,4);add("WAVEfmt ");le(16,4);le(1,2);le(1,2);le(rate,4);le(rate*2,4);le(2,2);le(16,2);add("data");le(samples*2,4);
 for(unsigned i=0;i<samples;++i){double t=double(i)/rate,local=std::fmod(t,.16),freq=t<.16?660.:880.;
  double envelope=std::min(1.,local/.012)*std::max(0.,1.-local/.16);
  auto v=static_cast<short>(std::sin(6.283185307179586*freq*local)*4200.*envelope);le(static_cast<unsigned short>(v),2);}
}
void playChime(){if(!wave.empty()){soundPlayed=PlaySoundA(reinterpret_cast<LPCSTR>(wave.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT)!=FALSE;}}
bool syncState(Time now,bool notify){
 auto lockPath=path.parent_path()/L"state.lock";FileLock lock(lockPath);if(!lock.locked)return false;
 State remote;if(!readDisk(remote)){saveError=true;return false;}
 State merged=initialized?merge(baseline,snapshot(),remote):remote;
 auto ready=readyFarms(merged,now);bool changed=notify&&claimReady(merged,ready);
 // Create the file on first initialization as well, so subsequent deletion is not silently ignored.
 std::error_code ec;bool exists=std::filesystem::exists(path,ec);
 if(ec||((!(merged==remote)||!exists)&&!writeDisk(merged))){saveError=true;return false;}
 apply(merged);baseline=std::move(merged);initialized=true;saveError=false;
 // Audio is played only by the client that atomically claimed the new generation.
 if(changed&&sound)playChime();
 if(notify&&shortcutAdded&&!ready.empty()&&(ready!=lastReady||(wasVisible&&!visible)))api->QuickAccess_Notify(shortcutId);
 lastReady=std::move(ready);wasVisible=visible;return true;
}
void toggle(const char*,bool released){if(!released)toggleRequests.fetch_add(1,std::memory_order_relaxed);}
void registerShortcut(){
 if(shortcutAdded)return;
 // Retry until both textures have actually been created, avoiding the generic fallback icon.
 if(!api->Textures_Get("GT_ICON")||!api->Textures_Get("GT_ICON_HOVER"))return;
 api->QuickAccess_Add(shortcutId,"GT_ICON","GT_ICON_HOVER",toggleId,"Gathering Tracker");
 shortcutAdded=true;if(!lastReady.empty())api->QuickAccess_Notify(shortcutId);
}
UINT wnd(HWND,UINT msg,WPARAM w,LPARAM l){if((msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&!(l&(1LL<<30))){
 if(w==static_cast<WPARAM>(key.load()))pressed=true;
 if(w==VK_SHIFT||w==VK_LSHIFT||w==VK_RSHIFT)samplePressed=true;
 }return msg;}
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
void tick(){
 const auto now=wall();const auto t=mono();bool input=pressed.exchange(false);
 if(toggleRequests.exchange(0,std::memory_order_relaxed)%2)visible=!visible;
 registerShortcut();
 if(t>=nextSync){nextSync=t+(tracker.dirty?.2:1.);syncState(now,true);}
 if(!initialized)return;

 bool live=nexus&&mumble&&identity&&nexus->IsGameplay;
 if(mumble&&(!tickSeen||mumble->UITick!=lastTick)){lastTick=mumble->UITick;lastTickAt=t;tickSeen=true;}
 live=live&&tickSeen&&t-lastTickAt<2.0;
 std::string n=live?name():std::string(); unsigned m=live?mumble->Context.MapID:0;
 live=live&&!n.empty()&&m&&identity->MapID==m;
 if(!live){if(!suspended){suspended=true;suspendedAt=t;}tracker.suspend();if(t-suspendedAt>30)tracker.disconnect();}
 else {Context next{n,m,mumble->Context.InstanceID};if(suspended){input=false;if(tracker.context&&*tracker.context==next)tracker.visitLast=0;}if(!tracker.context||!(*tracker.context==next)){input=false;vision.learning=0;}suspended=false;tracker.enter(next);bool eligible=mumble->Context.IsGameFocused&&!mumble->Context.IsTextboxFocused&&!mumble->Context.IsMapOpen&&!mumble->Context.IsInCombat&&mumble->Context.MountIndex==Mumble::EMountIndex::None&&!(t-lastUiFrame<.5&&uiCapturesKeyboard);tracker.frame(t,now,pos(),input,eligible);}
 // Flush a completed observation promptly; failed lock acquisition is retried next tick.
 if(tracker.dirty&&t>=nextSync-.8){nextSync=t+.2;syncState(now,true);}
}
int sampleX=0,sampleY=0;bool captureSample=false;
void readLoot(){
 if(vision.learning){
  if(!visible||suspended||!tracker.context||!tracker.characters[tracker.context->name].visual){vision.learning=0;captureSample=false;return;}
  if(captureSample){captureSample=false;vision.learn(api->SwapChain,sampleX,sampleY);}
  return;
 }
 if(!tracker.pending||!tracker.visualAttempt)return;
 auto t=mono();
 if(t<vision.next&&vision.next-.125>=tracker.started)return;
 vision.next=t+.125;
 tracker.observe(vision.scan(api->SwapChain));
}
void render(){
 auto mouse=ImGui::GetIO().MousePos;
 captureSample=samplePressed.exchange(false)&&vision.learning&&ImGui::IsMousePosValid(&mouse);
 if(captureSample){sampleX=int(mouse.x);sampleY=int(mouse.y);}
 lastUiFrame=mono();uiCapturesKeyboard=ImGui::GetIO().WantCaptureKeyboard;
 if(!visible)return;
 const auto now=wall();bool live=tracker.context.has_value()&&!suspended&&mumble&&identity;
 std::string n=live?tracker.context->name:std::string();unsigned m=live?tracker.context->map:0;
 ImGui::SetNextWindowSize(ImVec2(490,0),ImGuiCond_FirstUseEver);
 if(ImGui::Begin("Gathering Tracker",&visible)){
  if(!initialized){ImGui::TextUnformatted("Waiting for shared state...");if(saveError)ImGui::TextUnformatted("Could not read shared state");ImGui::End();return;}
  if(!lastReady.empty())ImGui::TextColored(ImVec4(.4f,.85f,.5f,1),"%d farm routes ready",(int)lastReady.size());
  if(ImGui::BeginCombo("Characters","Select characters")){for(auto& [ch,c]:tracker.characters){ImGui::PushID(ch.c_str());if(ImGui::Checkbox(ch.c_str(),&c.watch)){tracker.dirty=true;tracker.cancel();if(tracker.context&&tracker.context->name==ch&&!c.watch)tracker.visitLast=0;}ImGui::PopID();}ImGui::EndCombo();}
  if(ImGui::BeginTable("timers",3,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_RowBg)){
   ImGui::TableSetupColumn("Character");ImGui::TableSetupColumn("Straits");ImGui::TableSetupColumn("Malchor");ImGui::TableHeadersRow();
   for(auto& [ch,c]:tracker.characters)if(c.watch){ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted(ch.c_str());ImGui::TableSetColumnIndex(1);timer(ch,51,now);ImGui::TableSetColumnIndex(2);timer(ch,65,now);}ImGui::EndTable();}
  if(tracker.pending)ImGui::TextUnformatted("Detecting gathering...");
  if(live&&tracker.lastLoot)ImGui::Text("Elder Wood Log: +%d (estimated), %d tree(s)",tracker.lastLoot,tracker.lastNodes);
  if(live&&tracker.characters[n].visual)ImGui::Text("Loot: %s",vision.status);
  if(saveError)ImGui::TextUnformatted("Could not save data");
  if(ImGui::CollapsingHeader("Settings / calibration")){
   if(ImGui::Checkbox("Sound notification",&sound))tracker.dirty=true;
   ImGui::TextWrapped("Shared state: %s",path.u8string().c_str());
   int minutes=tracker.cooldown/60;if(ImGui::SliderInt("Respawn (minutes)",&minutes,1,120)){tracker.cooldown=minutes*60;tracker.dirty=true;}
   if(ImGui::SliderFloat("Normal gathering (seconds)",&tracker.seconds,.5f,6.f))tracker.dirty=true;
   if(ImGui::SliderFloat("Node radius (meters)",&tracker.radius,.5f,8.f))tracker.dirty=true;
   if(ImGui::Checkbox("Estimate remaining nodes on map/character change",&tracker.infer))tracker.dirty=true;
   if(live){auto& c=tracker.characters[n];if(ImGui::Checkbox("Quickness / fast gathering (current character)",&c.quick)){tracker.cancel();tracker.dirty=true;}}
   if(live){
    auto& c=tracker.characters[n];
    bool changed=ImGui::Checkbox("Visual Elder Wood + auto Reaping (beta)",&c.visual);
    if(ImGui::Checkbox("Assume Glyph of Reaping on axe",&c.reaping)||changed){
     tracker.cancel();tracker.visitLast=0;tracker.dirty=true;
    }
    if(c.visual){
     ImGui::TextWrapped("Point at the center of an Elder Wood icon in the loot feed and tap Shift. Relearning clears quantity samples.");
     if(ImGui::Button("Learn icon")){tracker.cancel();vision.learning=1;}
     if(vision.profile.calibrated()){
      ImGui::SliderInt("Stack size",&vision.quantity,2,50);
      if(ImGui::Button("Learn stack number")){tracker.cancel();vision.learning=2;}
      ImGui::TextWrapped("Point at the center of the number left of the item name and tap Shift.");
      ImGui::TextUnformatted("Known sizes:");
      for(auto& l:vision.profile.labels){ImGui::SameLine();ImGui::Text("%d",l.quantity);}
     }
     if(vision.learning){
      ImGui::Text("Waiting for Shift on %s",vision.learning==1?"icon":"number");
      if(ImGui::Button("Cancel sample"))vision.learning=0;
     }
    }else vision.learning=0;
   }
   int k=key.load();if(ImGui::InputInt("Interaction key (Windows VK; F=70)",&k)){key=std::clamp(k,1,255);tracker.dirty=true;}
   if(live&&count(m)){auto& ps=tracker.points[m];ImGui::Text("%s: %d/%d calibrated",mapName(m),(int)ps.size(),count(m));
    if((int)ps.size()<count(m)&&ImGui::Button("Record current tree position")){auto p=pos();bool duplicate=false;for(auto q:ps)if(distance(p,q)<1.f)duplicate=true;if(!duplicate){ps.push_back(p);tracker.dirty=true;}}
    if(!ps.empty()&&ImGui::Button("Undo last position")){int i=(int)ps.size()-1;ps.pop_back();for(auto& [k,f]:tracker.farms)if(k.second==m){f.nodes[i]=0;f.inferred=0;}tracker.cancel();tracker.dirty=true;}
   }
   if(live&&count(m)&&ImGui::Button("Clear current character/map timers")){tracker.farms.erase({n,m});tracker.lastLoot=tracker.lastNodes=0;tracker.visitLast=0;tracker.cancel();tracker.dirty=true;}
   ImGui::TextUnformatted("~ = inferred; Unknown = no observation yet.");
  }
 }ImGui::End();
}
void onLoad(AddonAPI_t* a){
 api=a;ImGui::SetCurrentContext((ImGuiContext*)a->ImguiContext);ImGui::SetAllocatorFunctions((void*(*)(size_t,void*))a->ImguiMalloc,(void(*)(void*,void*))a->ImguiFree);
 nexus=(NexusLinkData_t*)a->DataLink_Get(DL_NEXUS_LINK);mumble=(Mumble::Data*)a->DataLink_Get(DL_MUMBLE_LINK);identity=(Mumble::Identity*)a->DataLink_Get(DL_MUMBLE_LINK_IDENTITY);
 auto dir=std::filesystem::u8path(a->Paths_GetAddonDirectory("gathering-tracker"));
 vision.load(dir);
 DWORD size=GetEnvironmentVariableW(L"GW2_GATHERING_TRACKER_DIR",nullptr,0);
 if(size>1){std::wstring value(size,L'\0');DWORD got=GetEnvironmentVariableW(L"GW2_GATHERING_TRACKER_DIR",value.data(),size);if(got&&got<size){value.resize(got);dir=value;}}
 std::error_code ec;std::filesystem::create_directories(dir,ec);path=dir/"state.txt";
 prepareSound();
 a->Textures_LoadFromMemory("GT_ICON",treeIcon,sizeof(treeIcon),nullptr);
 a->Textures_LoadFromMemory("GT_ICON_HOVER",treeHover,sizeof(treeHover),nullptr);
 a->InputBinds_RegisterWithString(toggleId,toggle,"(null)");
 a->GUI_RegisterCloseOnEscape("Gathering Tracker",&visible);
 a->WndProc_Register(wnd);a->GUI_Register(RT_PreRender,tick);a->GUI_Register(RT_Render,render);a->GUI_Register(RT_PostRender,readLoot);
}
void onUnload(){
 api->GUI_Deregister(readLoot);api->GUI_Deregister(tick);api->GUI_Deregister(render);api->WndProc_Deregister(wnd);
 api->GUI_DeregisterCloseOnEscape("Gathering Tracker");if(shortcutAdded){api->QuickAccess_Remove(shortcutId);shortcutAdded=false;}api->InputBinds_Deregister(toggleId);
 tracker.disconnect();if(initialized&&tracker.dirty)for(int i=0;i<10;++i){if(syncState(wall(),false))break;Sleep(20);}
 if(soundPlayed)PlaySoundA(nullptr,nullptr,0);
}

}
extern "C" __declspec(dllexport) AddonDefinition_t* GetAddonDef(){static AddonDefinition_t d{};d.Signature=0x6B7A4E21;d.APIVersion=NEXUS_API_VERSION;d.Name="Gathering Tracker";d.Author="Gathering Tracker";d.Description="Estimated gathering cooldowns";d.Version.Major=0;d.Version.Minor=3;d.Load=onLoad;d.Unload=onUnload;d.Flags=AF_None;d.Provider=UP_None;return &d;}
