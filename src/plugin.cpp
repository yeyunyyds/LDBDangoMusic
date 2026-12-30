#include "build_features.hpp"
#if DANGO_DIAGNOSTICS
extern "C" __declspec(dllexport) const char DangoBuildFlavor[]="DANGO_DIAGNOSTICS_ENABLED";
#else
extern "C" __declspec(dllexport) const char DangoBuildFlavor[]="DANGO_PRODUCTION_NO_DIAGNOSTICS";
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <tlhelp32.h>
#include <d3d9.h>
#include <shellapi.h>
#include <atomic>
#include <memory>
#include <thread>
#include <chrono>
#include <process.h>
#include "plugin_lifetime.hpp"
#include "plugin_log.hpp"
#include "present_broker/runtime.hpp"
#include <mutex>
#include <condition_variable>
#include <fstream>
#include <filesystem>
#include <map>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include "l4n/l4n_plugin.h"
#include "core.hpp"
#include "present_target.hpp"
#include "presentation.hpp"
#include "peak_style.hpp"
#include "glyph_atlas.hpp"
#include "font_catalog_win.hpp"
#include "visual_effects.hpp"
#include "visual_presets.hpp"
#include "lyrics_settings.hpp"
#include "render_lifecycle.hpp"
#include "runtime_demand.hpp"
#include "lyric_lifecycle.hpp"
#include "player_session.hpp"
#include "sync/runtime.hpp"
#include "media_protocol.hpp"
#include "folia_native.hpp"
#include "auto_music_source.hpp"
#include "config_save_policy.hpp"
#include "visual_camera_client.hpp"
#include "cinematic_camera.hpp"
#include "cinematic_recovery.hpp"
#include "cinematic_bird.hpp"
#include "cinematic_architecture.hpp"
#include "cinematic_ground.hpp"
#include "cinematic_subject.hpp"
#include "netease_native.hpp"
#include "camera_diagnostics.hpp"
#include "source_camera.hpp"
#include "source_scene_matrix.hpp"
#include "f7_queue_guard.hpp"
#include "world_follow_d3d.hpp"
#include "world_follow_recovery.hpp"
#include "world_follow_fallback.hpp"
#include "source_roster.hpp"
#include "source_walls.hpp"
#include "source_entities.hpp"
#include "entity_follow.hpp"
#include "entity_auto.hpp"
#include "lyric_motion.hpp"
#include "hud_menu_policy.hpp"
#include "native_hud.hpp"
#include "menu_pages.hpp"
#include "menu_catalog.hpp"
#include "settings_reset.hpp"
static_assert(sizeof(void*)==4,"Pure L4N plugin must be x86");
struct PresentInfo {bool is_swapchain_present=false;IDirect3DSwapChain9* swap_chain=nullptr;};
namespace {
using namespace dango;
void captureSourceFeatures(const GameCameraFrame& frame);
bool cameraCaptureNeeded();
void stopExternalCameraTest();
void startExternalCameraTest();
void tickExternalCameraTest(const GameCameraFrame& frame);
hud::NativeHud nativeHud;
std::shared_ptr<const follow::Settings> followSettings=std::make_shared<follow::Settings>();
std::atomic<bool> followPositionPreview{false};
autofollow::Selector autoSelector;std::vector<autofollow::Type> autoTypes=autofollow::catalogue();
movement::Tracker entityTracker;
std::string followNotice;uint64_t followNoticeUntil=0;
uint64_t lastFollowRevision=0;
std::string buildNativeMenu(uintptr_t);
void activateNativeMenu(uintptr_t);
void closeNativeMenu();
void updateHudAppearance(const hud::Appearance&);
std::string nativeMenuNotice();
const char* nativeEntryMenu();
int64_t now(){return static_cast<int64_t>(GetTickCount64());}
// Independent high-resolution monotonic clock for camera motion.
double motionNow(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
thread_local Config cfg;
struct MenuNotice {uint64_t tick=0;std::string text;};
std::shared_ptr<const MenuNotice> menuNotice=std::make_shared<MenuNotice>();
std::shared_ptr<const Config> settings=std::make_shared<Config>(),pendingSave,savedSettings=std::make_shared<Config>();
std::mutex settingsMutex;std::atomic<int> saveState{0};thread_local std::shared_ptr<const Config> renderedSettings;
HMODULE ownModule=nullptr;std::filesystem::path ownPath;
std::filesystem::path directory;using LogFn=void(*)(int,const char*);LogFn logger=nullptr;
constexpr int LDB_HOST_LOG_INFO=0,LDB_HOST_LOG_WARNING=1,LDB_HOST_LOG_ERROR=2;
// User opt-in is saved; session/ownership remain runtime-only.
std::atomic<bool> externalCameraTest{false},externalCameraActive{false};
std::mutex externalCameraMutex;
std::atomic<uint64_t> nextAfkIdlePoll{0};
int appliedAfkIdle=-1,appliedNativeOnInput=-1; // protected by externalCameraMutex
bool externalCameraInitialized=false,externalCameraTraceProbed=false;
std::uint64_t externalCameraLastFrame=0;
std::uint32_t externalCameraEpoch=0;
void* externalCameraTrace=nullptr;
cinematic::Director externalDirector;
cinematic::Recovery cinematicRecovery;
cinematic::BirdDirector cinematicBird;uint64_t cinematicBirdSample=0;uint32_t cinematicBirdCombat=0;
double cinematicTrackAt=0;uint64_t cinematicMissingSince=0,cinematicBlockedSince=0;bool cinematicPathBlocked=false,cinematicDynamicPanel=false;
 cinematic::RenderActor cameraActor;
 cinematic::MotionController cameraMotion;
uint64_t cinematicLookaheadAt=0;bool cinematicLookaheadBlocked=false;
 cinematic::RecoveryGate recoveryGate;
cinematic::Tracker cinematicActor;
std::optional<int> cinematicCharacter;
bool cinematicActorFresh=false;
uint64_t cinematicLastMissingLog=0,cinematicLastViewMismatchLog=0;
uint64_t cinematicSampleAt=0,cinematicVisibilityAt=0,cinematicSerial=0;
cinematic::Composition cinematicPanels;
cinematic::GroundTrack cinematicGround;std::string cinematicGroundKey;uint64_t cinematicGroundGeneration=0;uint32_t cinematicGroundEpoch=0;
struct CinematicLyricShot {cinematic::Composition panels;cinematic::Actor actor;cinematic::Style style=cinematic::Style::Orbit;std::string key;uint64_t generation=0,visibilityTick=0;int index=0;bool firstVisible=false,secondVisible=false,dynamic=false;std::vector<cinematic::GroundAnchor> ground;};
std::shared_ptr<const CinematicLyricShot> cinematicLyricShot=std::make_shared<CinematicLyricShot>();
std::atomic<bool> fontPreview{false},fontReloadRequested{false};
std::atomic<bool> positionPreview{false},wallPositionPreview{false},positionPreviewMotion{false};bool lastPositionPreview=false,lastWallMode=false,escapeHeld=false;uint64_t layoutGeneration=0;
PlaybackDisplay playbackDisplay;
PlaybackCursor playbackCursor;LyricLifecycle worldLyricLifecycle,entityLyricLifecycle;std::atomic<int> visibleLyricIndex{-1};std::atomic<uint64_t> presentationCount{0},restoreErrors{0};
std::atomic<bool> stopping{false};HANDLE worker=nullptr;std::mutex sleepMutex;std::condition_variable wake;
std::shared_ptr<const State> snapshot=std::make_shared<State>();
std::atomic<bool> syncResetRequested{false},displayResetRequested{false};std::atomic<uint64_t> resetDisplayRevision{0};unsigned presetScope=0;
sync::Requests syncRequests;std::shared_ptr<const sync::Status> syncStatus=std::make_shared<sync::Status>();
bool presentLogged[2]={false,false};uint64_t reportedErrors=0;bool drewPixels=false;
void note(const std::string& message){if(logger)logger(LDB_HOST_LOG_INFO,message.c_str());}
struct WorldAnchors {
 std::string key;uint32_t epoch=0;bool ready=false;int currentIndex=-1,previousIndex=-1;Vec3 current{},previous{},test{},lastEye{};LyricAnchorSlots slots;
 void reset(){slots.reset();ready=false;currentIndex=previousIndex=-1;key.clear();}
 void update(const GameCameraFrame& frame,const CameraPose& pose,const std::string& song,int at){
 if(!ready||epoch!=frame.epoch||key!=song||length(pose.eye-lastEye)>1024){reset();ready=true;epoch=frame.epoch;key=song;test=anchorAt(pose,cfg.worldDistance,0,18);}
 lastEye=pose.eye;
 if(at>=0&&currentIndex!=at){previous=current;previousIndex=currentIndex;int slot=at%cfg.layout.lyricCount;Vec3 fallback{};if(componentAnchor(frame,pose,cfg.layout.lyrics[size_t(slot)],fallback))current=slots.select(slot,cfg.reuseVisibleAnchor,frame,fallback,pose.eye,cfg.layout.lyrics[size_t(slot)].distance,cfg.reuseDistanceFactor);currentIndex=at;}
 }
};
WorldAnchors anchors;
uint32_t deviceGeneration=0;
#if DANGO_DIAGNOSTICS
CameraQueue<> cameraQueue;uint64_t nextCameraCapture=0;
void captureCamera(IDirect3DDevice9* device,const PresentInfo* present){
 if(!cfg.cameraDiagnostics)return;auto tick=uint64_t(now());if(tick<nextCameraCapture)return;nextCameraCapture=tick+250;
 CameraSample s;s.tick=tick;s.chain=reinterpret_cast<uintptr_t>(present->swap_chain);s.path=present->is_swapchain_present;s.generation=deviceGeneration;
 D3DMATRIX view{},projection{};D3DVIEWPORT9 viewport{};
 s.viewResult=device->GetTransform(D3DTS_VIEW,&view);s.projectionResult=device->GetTransform(D3DTS_PROJECTION,&projection);s.viewportResult=device->GetViewport(&viewport);
 std::memcpy(s.view.data(),&view,sizeof(view));std::memcpy(s.projection.data(),&projection,sizeof(projection));
 s.viewport={float(viewport.X),float(viewport.Y),float(viewport.Width),float(viewport.Height),viewport.MinZ,viewport.MaxZ};cameraQueue.push(s);
}
struct CameraWriter {
 std::ofstream file;size_t bytes=0,records=0;bool attempted=false,disabled=false;
 void drain(){if(!cfg.cameraDiagnostics)return;
 if(!attempted){attempted=true;try{std::filesystem::create_directories(directory);auto path=directory/("camera-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(now())+".jsonl");file.open(path,std::ios::out|std::ios::binary|std::ios::app);if(!file)throw std::runtime_error("Cannot open diagnostic file");note("L4D2DangoMusic camera diagnostic="+path.u8string()+" sample=4Hz max=2MiB/2400records; matrices unconfirmed");}catch(const std::exception& e){disabled=true;note(std::string("L4D2DangoMusic camera diagnostic disabled: ")+e.what());}}
 CameraSample s;while(cameraQueue.pop(s)){if(disabled)continue;auto json=cameraJson(s);json["dropped_total"]=cameraQueue.dropped.load();json["lyric_index"]=visibleLyricIndex.load();json["presentations"]=presentationCount.load();json["restore_errors"]=restoreErrors.load();auto music=std::atomic_load(&snapshot);json["player"]={{"connected",music->connected},{"playing",music->playing},{"generation",music->generation},{"position_ms",music->position},{"sampled_ms",music->sampled},{"timeline_lines",music->timeline.size()},{"message",music->message}};json["position_preview"]=positionPreview.load();auto camera=std::atomic_load(&source_camera::snapshot);json["source_camera"]={{"capture_state",source_camera::captureState.load()},{"captured_frames",source_camera::capturedFrames.load()},{"active",camera->active},{"tick_ms",camera->tick},{"epoch",camera->epoch},{"world_to_view",camera->worldToView},{"world_to_clip",camera->worldToClip},{"width",camera->width},{"height",camera->height}};auto line=json.dump()+"\n";if(bytes+line.size()>2*1024*1024||records>=2400){disabled=true;note("L4D2DangoMusic camera diagnostic reached limit; restart to capture again");continue;}file<<line;if(!file){disabled=true;note("L4D2DangoMusic camera diagnostic write failed");continue;}bytes+=line.size();++records;}if(file)file.flush();
 }
};
#else
void captureCamera(IDirect3DDevice9*,const PresentInfo*){}
struct CameraWriter{void drain(){}};
#endif
bool checked(HRESULT hr,unsigned stage,const char* operation){if(SUCCEEDED(hr))return true;auto bit=uint64_t(1)<<stage;if(!(reportedErrors&bit)){reportedErrors|=bit;char msg[256];std::snprintf(msg,sizeof(msg),"L4D2DangoMusic render-error operation=%s hr=0x%08lx",operation,static_cast<unsigned long>(hr));if(logger)logger(LDB_HOST_LOG_WARNING,msg);}return false;}
void publish(State s){auto old=std::atomic_load(&snapshot);if(old->connected!=s.connected||old->playing!=s.playing||old->generation!=s.generation||old->message!=s.message)note("Player state connected="+std::to_string(s.connected)+" playing="+std::to_string(s.playing)+" generation="+std::to_string(s.generation)+" position_ms="+std::to_string(s.position)+" timeline_lines="+std::to_string(s.timeline.size())+" message="+s.message);std::atomic_store(&snapshot,std::make_shared<const State>(std::move(s)));}
struct Internet {HINTERNET h; explicit Internet(HINTERNET v):h(v){if(!h)throw std::runtime_error("WinHTTP handle failed");}~Internet(){WinHttpCloseHandle(h);}Internet(const Internet&)=delete;};
std::string httpGetRaw(const wchar_t* path,size_t limit,unsigned port=0,const wchar_t* headers=nullptr){
 Internet session(WinHttpOpen(L"L4D2DangoMusic/1.2.3-rc1",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
 WinHttpSetTimeouts(session.h,500,500,500,500);
 Internet connection(WinHttpConnect(session.h,L"127.0.0.1",static_cast<INTERNET_PORT>(port?port:cfg.port),0));
 Internet request(WinHttpOpenRequest(connection.h,L"GET",path,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,0));
 DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy)))throw std::runtime_error("Cannot disable HTTP redirects");
 if(!WinHttpSendRequest(request.h,headers?headers:WINHTTP_NO_ADDITIONAL_HEADERS,headers?DWORD(-1):0,WINHTTP_NO_REQUEST_DATA,0,0,0)||!WinHttpReceiveResponse(request.h,nullptr))throw std::runtime_error("Player API unavailable");
 DWORD code=0,length=sizeof(code);if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&code,&length,WINHTTP_NO_HEADER_INDEX)||code!=200)throw std::runtime_error("Player HTTP status rejected");
 std::string body;char buffer[8192];DWORD count=0;auto deadline=now()+2000;
 for(;;){if(stopping||now()>deadline)throw std::runtime_error("Request cancelled or timed out");if(!WinHttpReadData(request.h,buffer,sizeof(buffer),&count))throw std::runtime_error("Read failed");if(!count)break;if(body.size()+count>limit)throw std::runtime_error("Response too large");body.append(buffer,count);}
 return body;
}
nlohmann::json get(const wchar_t* path,size_t limit){return nlohmann::json::parse(httpGetRaw(path,limit));}
constexpr auto statusPath=L"/status?filter=status,name,singer,duration,progress,playbackRate";
void run() noexcept {
 try {cfg=*std::atomic_load(&settings);CameraWriter cameraWriter;PlayerSession player;sync::Runtime syncRuntime(syncRequests,note);folia::Native foliaNative;netease::Native neteaseNative(&stopping,note);int activeSource=-1;uint64_t lastSelectionRevision=0,sourceEpoch=0,lastPublishedRevision=0;sync::Provider lastProvider=sync::Provider::Unavailable;int autoSource=0;int64_t nextAutoProbe=0;auto demoStart=now();
 while(!stopping||std::atomic_load(&pendingSave)){
 cfg=*std::atomic_load(&settings);if(syncResetRequested.exchange(false))syncRuntime.reset();source_roster::enabled=cfg.sync.enabled&&cfg.sync.discover;
 sync::Provider provider=sync::Provider::Unavailable;
 if(activeSource!=cfg.musicSource||lastSelectionRevision!=cfg.playbackSourceRevision){lastSelectionRevision=cfg.playbackSourceRevision;activeSource=cfg.musicSource;foliaNative.reset();autoSource=0;nextAutoProbe=0;player=PlayerSession{};publish(player.disconnect(now()));}
 if(auto requested=std::atomic_exchange(&pendingSave,std::shared_ptr<const Config>{})){saveState=1;try{auto path=directory/L"config.json";nlohmann::json stored=nlohmann::json::object();if(std::filesystem::exists(path)){std::ifstream old(path);stored=nlohmann::json::parse(old);if(!stored.is_object())throw std::runtime_error("Existing config is not an object");}stored.update(encodeConfig(*requested));std::filesystem::create_directories(directory);auto temp=directory/L"config.json.tmp";{std::ofstream file(temp,std::ios::binary|std::ios::trunc);file<<stored.dump(2)<<'\n';file.flush();if(!file)throw std::runtime_error("Config write failed");}savepolicy::commit([&](){
 if(std::filesystem::exists(path)){
  auto backup=directory/L"config.json.bak";
  // Native Windows overwrite semantics, independent of filesystem copy_file.
  if(!CopyFileW(path.c_str(),backup.c_str(),FALSE))throw std::runtime_error("CopyFileW error "+std::to_string(GetLastError()));
 }
 },[&](){if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Config replace failed: "+std::to_string(GetLastError()));},[](const std::string& warning){note(warning);});std::atomic_store(&savedSettings,requested);saveState=2;note("Settings saved");}catch(const std::exception& e){saveState=-1;note(e.what());}}
 if(stopping.load())break;
 cameraWriter.drain();source_entities::drain(directory);try{State s;
 if(cfg.demo){provider=sync::Provider::Demo;s.connected=s.playing=true;s.title="Offline demonstration";s.key="demo";s.duration=16000;s.position=(now()-demoStart)%16000;s.sampled=now();s.timeline=parse("[00:01.00]<1000,500>你好 <1500,500>求生之路\n[00:05.00]Left and right floating lyrics\n[00:09.00]暂停、换歌与逐字时间轴\n[00:13.00]L4D2DangoMusic");s.message="Offline demo";}
 else {
 auto fetch=[](const wchar_t* path,size_t limit,unsigned port,const wchar_t* header){return nlohmann::json::parse(httpGetRaw(path,limit,port,header));};
 auto readLx=[&](){return status(get(statusPath,65536),now());};
 auto readFolia=[&](){return foliaNative.status(fetch,[](){return now();});};
 auto readNetease=[&](){return neteaseNative.status();};
 std::optional<State> lxProbe,foliaProbe,neteaseProbe;
 int selected=cfg.musicSource;
 if(selected==0){
  if(now()>=nextAutoProbe){
   // Probe status, not lyrics, only on the existing music worker. A paused
   // LX API must not mask a playing Folia source.
   try{lxProbe=readLx();}catch(...){}
   try{foliaProbe=readFolia();}catch(...){}
   if(!(lxProbe&&lxProbe->playing)&&!(foliaProbe&&foliaProbe->playing)){
    try{neteaseProbe=readNetease();}catch(...){}
   }
   const std::array<autosource::Probe,3> candidates{{
    {1,lxProbe&&lxProbe->connected,lxProbe&&lxProbe->playing},
    {8,foliaProbe&&foliaProbe->connected,foliaProbe&&foliaProbe->playing},
    {3,neteaseProbe&&neteaseProbe->connected,neteaseProbe&&neteaseProbe->playing}}};
   const int next=autosource::choose(candidates,autoSource);
   if(next!=autoSource){autoSource=next;player=PlayerSession{};publish(player.disconnect(now()));note("Auto music source: "+std::string(next==8?"Folia Stage API":next==1?"LX local API":next==3?"Netease native":"unavailable"));}
   nextAutoProbe=now()+2000;
  }
  selected=autoSource;
 }
 auto reuse=[](std::optional<State>& cached,auto read){if(cached){auto state=std::move(*cached);cached.reset();return state;}return read();};
 if(selected==3){provider=sync::Provider::Netease;player.poll([&](){return reuse(neteaseProbe,readNetease);},[&](){return neteaseNative.lyrics();},[](){return now();},[](State state){if(state.message=="Connected to BLF / LX")state.message="Netease native lyrics ready";publish(std::move(state));});}
 else if(selected==8){provider=sync::Provider::Folia;player.poll([&](){return reuse(foliaProbe,readFolia);},[&](){return foliaNative.lyrics(fetch);},[](){return now();},[](State state){if(state.message=="Connected to BLF / LX")state.message="Synchronized lyrics ready";state.message="Folia: "+state.message;publish(std::move(state));});}
 else if(selected==1){provider=sync::Provider::LX;player.poll([&](){return reuse(lxProbe,readLx);},[](){return peak::splitTimeline(lyrics(get(L"/lyric-all",2*1024*1024)));},[](){return now();},[](State state){publish(std::move(state));});}
 else throw std::runtime_error("Auto: no available LX, Folia or Netease source");
 }
 if(cfg.demo)publish(std::move(s));
 }catch(const std::exception& e){provider=sync::Provider::Unavailable;bool wasOnline=player.online;auto disconnected=player.disconnect(now());disconnected.message=e.what();publish(std::move(disconnected));if(wasOnline)note(std::string("Player disconnected; lyric cache invalidated: ")+e.what());}

 auto resetRevision=resetDisplayRevision.load();if(resetRevision&&cfg.playbackSourceRevision>=resetRevision)resetDisplayRevision.compare_exchange_strong(resetRevision,0);
 if(provider!=lastProvider||lastPublishedRevision!=cfg.playbackSourceRevision){lastProvider=provider;lastPublishedRevision=cfg.playbackSourceRevision;++sourceEpoch;}
 if(!stopping){auto local=cfg.demo?std::make_shared<const State>():std::atomic_load(&snapshot);sync::SourceContext source{provider,cfg.playbackSourceRevision,sourceEpoch};auto sourceGuard=[&](){auto latest=std::atomic_load(&settings);if(syncResetRequested.load()||!latest->sync.enabled||!latest->sync.discover||latest->playbackSourceRevision!=source.revision||latest->demo||latest->musicSource>1||!sync::lxAllowed(source))throw std::runtime_error("LX-only command cancelled: selected music source changed");};auto result=syncRuntime.tick(cfg.sync,*local,now(),[&](){sourceGuard();return status(get(statusPath,65536),now());},[&](const std::string& path){sourceGuard();std::wstring w(path.begin(),path.end());auto response=httpGetRaw(w.c_str(),4096);if(response!="OK")throw std::runtime_error("LX control did not return OK");},source,*std::atomic_load(&source_roster::snapshot),[&](const std::string& uri){sourceGuard();if(uri.rfind("lxmusic://music/searchPlay?data=",0)!=0)throw std::runtime_error("Unsupported LX Scheme action");std::wstring w(uri.begin(),uri.end());auto result=reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",w.c_str(),nullptr,nullptr,SW_SHOWNOACTIVATE));if(result<=32)throw std::runtime_error("LX Scheme dispatch failed; register lxmusic protocol; code="+std::to_string(result));},[&](){auto latest=std::atomic_load(&settings);return !syncResetRequested.load()&&latest->sync.enabled&&latest->sync.discover&&!latest->demo&&latest->musicSource<=1&&latest->playbackSourceRevision==source.revision;});std::atomic_store(&syncStatus,std::make_shared<const sync::Status>(std::move(result)));}
 std::unique_lock<std::mutex> lock(sleepMutex);wake.wait_for(lock,std::chrono::milliseconds(cfg.demo?50:(cfg.musicSource==8||(cfg.musicSource==0&&autoSource==8))?250:150),[]{return stopping.load();});
 }
 cameraWriter.drain();
 }catch(...){if(logger)logger(LDB_HOST_LOG_ERROR,"Music worker stopped unexpectedly");}
}
unsigned __stdcall musicWorkerMain(void*){run();return 0;}
std::wstring wide(const std::string& s){int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);if(n<=0)return L"";std::wstring w(n,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),w.data(),n);return w;}
struct Image {IDirect3DTexture9* texture=nullptr;int width=0,height=0;IDirect3DTexture9* halo=nullptr;float advance=0;glyphatlas::UV uv{},haloUv{};};
struct CachedImage {Image image;uint64_t used=0;size_t bytes=0;};
std::map<std::string,CachedImage> cache;
uint64_t glyphUse=0,glyphCacheGeneration=0;size_t glyphBytes=0;
struct AtlasPage {IDirect3DTexture9* texture=nullptr;glyphatlas::Shelf shelf;};
std::vector<AtlasPage> atlasPages;
bool atlasUnavailable=false;
HDC glyphDC=nullptr;HFONT glyphFont=nullptr;HGDIOBJ glyphPreviousFont=nullptr;
std::wstring privateGlyphFontPath;
struct FontResolution {LyricFont requested;std::string actual;bool fallback=false;};
std::shared_ptr<const FontResolution> fontResolution=std::make_shared<const FontResolution>();
void reportFont(const LyricFont& requested,const std::string& actual,bool fallback){auto old=std::atomic_load(&fontResolution);if(old->requested==requested&&old->actual==actual&&old->fallback==fallback)return;std::atomic_store(&fontResolution,std::make_shared<const FontResolution>(FontResolution{requested,actual,fallback}));note("Lyric font requested="+requested.face+" actual="+actual+" fallback="+std::to_string(fallback));}
HFONT fallbackGlyphFont=nullptr;
int glyphLineHeight=0;
void releasePrivateGlyphFont(){if(!privateGlyphFontPath.empty()){RemoveFontResourceExW(privateGlyphFontPath.c_str(),FR_PRIVATE|FR_NOT_ENUM,nullptr);privateGlyphFontPath.clear();}}
void clearAtlas(){
 for(auto& page:atlasPages)if(page.texture)page.texture->Release();
 atlasPages.clear();atlasUnavailable=false;
}
void clearGlyphFont(){
 if(glyphDC&&glyphPreviousFont)SelectObject(glyphDC,glyphPreviousFont);
 if(glyphFont)DeleteObject(glyphFont);
 if(fallbackGlyphFont)DeleteObject(fallbackGlyphFont);
 fallbackGlyphFont=nullptr;glyphLineHeight=0;
 if(glyphDC)DeleteDC(glyphDC);
 glyphDC=nullptr;glyphFont=nullptr;glyphPreviousFont=nullptr;
 releasePrivateGlyphFont();
}
bool prepareGlyphDC(){
 if(glyphDC&&glyphFont)return true;
 glyphDC=CreateCompatibleDC(nullptr);if(!glyphDC)return false;
 const auto& spec=cfg.lyricFont;
 auto selectFont=[&](const wchar_t* face,int weight,bool italic,bool strict){
  auto font=CreateFontW(-cfg.size,0,0,0,weight,italic?TRUE:FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,face);
  if(!font)return false;
  auto previous=SelectObject(glyphDC,font);
  if(!previous||previous==HGDI_ERROR){DeleteObject(font);return false;}
  wchar_t actual[LF_FACESIZE]{};
  if(strict&&(!GetTextFaceW(glyphDC,LF_FACESIZE,actual)||CompareStringOrdinal(face,-1,actual,-1,TRUE)!=CSTR_EQUAL)){
   SelectObject(glyphDC,previous);DeleteObject(font);return false;
  }
  glyphFont=font;glyphPreviousFont=previous;
  TEXTMETRICW tm{};if(GetTextMetricsW(glyphDC,&tm))glyphLineHeight=tm.tmHeight+tm.tmExternalLeading;
  return true;
 };
 // The default path is deliberately identical to v1.2.1.
 auto report=[&](bool fallback){wchar_t actual[LF_FACESIZE]{};int n=GetTextFaceW(glyphDC,LF_FACESIZE,actual);auto name=n>0?fontcatalog::utf8(actual,int(std::wcslen(actual))):std::string{};reportFont(spec,name,fallback);};
 if(spec==LyricFont{}){
  if(selectFont(L"Microsoft YaHei",FW_NORMAL,false,false)){report(false);return true;}
 }else{
  auto face=wide(spec.face);bool ready=!face.empty()&&face.size()<LF_FACESIZE;
  if(ready&&!spec.file.empty()){
   ready=false;
   if(validFontFile(spec.file)){
    try{
     const auto path=directory/L"fonts"/std::filesystem::u8path(spec.file);
     std::error_code ec;const auto bytes=std::filesystem::file_size(path,ec);
     if(!ec&&bytes>0&&bytes<=64u*1024u*1024u&&std::filesystem::is_regular_file(path,ec)&&!ec){
      auto native=path.wstring();
      if(AddFontResourceExW(native.c_str(),FR_PRIVATE|FR_NOT_ENUM,nullptr)>0){privateGlyphFontPath=std::move(native);ready=true;}
     }
    }catch(const std::exception&){ready=false;}
   }
  }
  if(ready&&selectFont(face.c_str(),spec.weight,spec.italic,true)){report(false);return true;}
  releasePrivateGlyphFont();
  if(selectFont(L"Microsoft YaHei",FW_NORMAL,false,false)){report(true);return true;}
 }
 reportFont(spec,"",true);DeleteDC(glyphDC);glyphDC=nullptr;return false;
}
float lyricLineHeight(){if(cfg.lyricFont==LyricFont{})return cfg.size*1.35f;if(!prepareGlyphDC())return cfg.size*1.35f;return std::max(cfg.size*1.35f,float(glyphLineHeight));}
// Upload only the occupied rectangle; preserve all already-cached atlas pixels.
// Use DEFAULT texture + SYSTEMMEM staging, not DISCARD on a shared texture.
IDirect3DTexture9* uploadGlyph(IDirect3DDevice9* dev,int width,int height,const std::vector<DWORD>& pixels,glyphatlas::UV& uv){
 constexpr unsigned side=1024,maxPages=8;
 if(!atlasUnavailable&&width<=int(side-2)&&height<=int(side-2)){
  glyphatlas::Rect rect;AtlasPage* page=nullptr;
  for(auto& candidate:atlasPages)if(candidate.shelf.reserve(unsigned(width),unsigned(height),rect)){page=&candidate;break;}
  if(!page&&atlasPages.size()<maxPages){
   IDirect3DTexture9* texture=nullptr;
   if(SUCCEEDED(dev->CreateTexture(side,side,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr))){
    atlasPages.push_back({texture,{}});page=&atlasPages.back();page->shelf.reserve(unsigned(width),unsigned(height),rect);
   }else atlasUnavailable=true;
  }
  if(page){
   IDirect3DSurface9* staging=nullptr;IDirect3DSurface9* destination=nullptr;
   bool copied=false;
   if(SUCCEEDED(dev->CreateOffscreenPlainSurface(width+2,height+2,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&staging,nullptr))){
    D3DLOCKED_RECT lock{};
    if(SUCCEEDED(staging->LockRect(&lock,nullptr,0))){
     for(int y=0;y<height+2;++y){
      auto row=reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits)+y*lock.Pitch);
      std::fill_n(row,width+2,0x00ffffffu);
      if(y>0&&y<=height)std::memcpy(row+1,pixels.data()+size_t(y-1)*width,size_t(width)*sizeof(DWORD));
     }
     staging->UnlockRect();
     if(SUCCEEDED(page->texture->GetSurfaceLevel(0,&destination))){
      POINT point{LONG(rect.x-1),LONG(rect.y-1)};
      copied=SUCCEEDED(dev->UpdateSurface(staging,nullptr,destination,&point));
     }
    }
   }
   if(destination)destination->Release();if(staging)staging->Release();
   if(copied){uv=glyphatlas::uv(rect,side);page->texture->AddRef();return page->texture;}
   atlasUnavailable=true; // retain existing pages, fall back to the proven path
  }
 }
 uv={};IDirect3DTexture9* texture=nullptr;
 if(FAILED(dev->CreateTexture(width,height,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr)))return nullptr;
 D3DLOCKED_RECT lock{};
 if(FAILED(texture->LockRect(0,&lock,nullptr,D3DLOCK_DISCARD))){texture->Release();return nullptr;}
 for(int y=0;y<height;++y)std::memcpy(static_cast<char*>(lock.pBits)+y*lock.Pitch,pixels.data()+size_t(y)*width,size_t(width)*sizeof(DWORD));
 texture->UnlockRect(0);return texture;
}
void releaseImage(const Image& im){if(im.texture)im.texture->Release();if(im.halo)im.halo->Release();}
void clearGlyphTextures(){for(auto& pair:cache)releaseImage(pair.second.image);cache.clear();glyphBytes=0;++glyphCacheGeneration;clearAtlas();}
void clear(){clearGlyphTextures();clearGlyphFont();}
// Only evict between frames, when no draw holds a borrowed Image.
void trimGlyphCache(){constexpr size_t maxBytes=64u*1024u*1024u;constexpr size_t maxEntries=2048;
 if(cache.size()<=maxEntries&&glyphBytes<=maxBytes)return;
 // Shelf pages cannot individually reclaim holes. Reset only between frames.
 if(!atlasPages.empty()){clearGlyphTextures();return;}
 std::vector<decltype(cache)::iterator> ordered;ordered.reserve(cache.size());for(auto it=cache.begin();it!=cache.end();++it)ordered.push_back(it);
 std::sort(ordered.begin(),ordered.end(),[](auto a,auto b){return a->second.used<b->second.used;});
 for(auto it:ordered){if(cache.size()<=maxEntries&&glyphBytes<=maxBytes)break;glyphBytes-=it->second.bytes;releaseImage(it->second.image);cache.erase(it);}
}
Image raster(IDirect3DDevice9* dev,const std::string& text){
 auto w=wide(text);if(w.empty()||w.size()>1024)return {};
 if(!prepareGlyphDC())return {};HDC dc=glyphDC;
 // Missing single BMP glyphs explicitly fall back; complex text uses GDI linking.
 struct RestoreFont {HDC dc;HGDIOBJ previous=nullptr;~RestoreFont(){if(previous&&previous!=HGDI_ERROR)SelectObject(dc,previous);}} restore{dc};
 if(cfg.lyricFont!=LyricFont{}&&w.size()==1&&w[0]>=32&&!(w[0]>=0xd800&&w[0]<=0xdfff)){
  WORD index=0;
  if(GetGlyphIndicesW(dc,w.data(),1,&index,GGI_MARK_NONEXISTING_GLYPHS)!=GDI_ERROR&&index==0xffff){
   if(!fallbackGlyphFont)fallbackGlyphFont=CreateFontW(-cfg.size,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
   if(fallbackGlyphFont)restore.previous=SelectObject(dc,fallbackGlyphFont);
  }
 }
 SIZE size{};if(!GetTextExtentPoint32W(dc,w.data(),static_cast<int>(w.size()),&size))return {};
 const int spacing=cfg.lyricFont.spacing;
 struct RestoreSpacing {HDC dc;int old=0;bool active=false;~RestoreSpacing(){if(active)SetTextCharacterExtra(dc,old);}} spacingGuard{dc};
 if(spacing&&w.size()>1){auto old=SetTextCharacterExtra(dc,spacing);if(old!=int(0x80000000u)){spacingGuard.old=old;spacingGuard.active=true;GetTextExtentPoint32W(dc,w.data(),static_cast<int>(w.size()),&size);}}
 int width=std::clamp<int>(size.cx+32,32,4096),height=cfg.size+32;
 if(cfg.lyricFont!=LyricFont{})height=std::max(height,int(size.cy)+32);
 if(height<=0||height>4096)return {};
 BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-height;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;void* bits=nullptr;
 HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);Image result;
 if(bmp&&bits){
  auto old=SelectObject(dc,bmp);
  if(!old||old==HGDI_ERROR){DeleteObject(bmp);return {};}
  struct BitmapGuard {HDC dc;HGDIOBJ old;HBITMAP bmp;~BitmapGuard(){SelectObject(dc,old);DeleteObject(bmp);}} guard{dc,old,bmp};
  PatBlt(dc,0,0,width,height,BLACKNESS);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));TextOutW(dc,16,16,w.data(),static_cast<int>(w.size()));GdiFlush();
  std::vector<DWORD> pixels(size_t(width)*height);auto src=static_cast<DWORD*>(bits);
  for(size_t i=0;i<pixels.size();++i){DWORD alpha=std::max({src[i]&255,(src[i]>>8)&255,(src[i]>>16)&255});pixels[i]=(alpha<<24)|0xffffff;}
  result.width=width;result.height=height;result.advance=float(std::max(0,int(size.cx)+(w.size()==1?spacing:0)));
  result.texture=uploadGlyph(dev,width,height,pixels,result.uv);
  if(result.texture&&cfg.glow){
   std::vector<float> mask(pixels.size());for(size_t i=0;i<mask.size();++i)mask[i]=float(pixels[i]>>24)/255;
   auto blurred=peak::blur(mask,width,height,2+int(cfg.glowRadius*4));
   for(size_t i=0;i<pixels.size();++i)pixels[i]=(DWORD(std::clamp(blurred[i],0.f,1.f)*255)<<24)|0xffffff;
   result.halo=uploadGlyph(dev,width,height,pixels,result.haloUv);
  }
 }else if(bmp)DeleteObject(bmp);
 return result;
}
Image image(IDirect3DDevice9* dev,const std::string& text){auto it=cache.find(text);if(it!=cache.end()){it->second.used=++glyphUse;return it->second.image;}auto im=raster(dev,text);if(im.texture){const size_t bytes=size_t(im.width)*im.height*4*(im.halo?2:1);cache.emplace(text,CachedImage{im,++glyphUse,bytes});glyphBytes+=bytes;}else checked(E_FAIL,7,"Create glyph texture (GDI/CreateTexture/LockRect)");return im;}
struct Vertex{float x,y,z,rhw;DWORD color;float u,v;};
void appendQuad(Vertex* out,const Vertex* v){constexpr unsigned order[]={0,1,2,2,1,3};for(unsigned i=0;i<6;++i)out[i]=v[order[i]];}
void remapUV(Vertex* vertices,unsigned count,glyphatlas::UV uv){
 for(unsigned i=0;i<count;++i){auto& v=vertices[i];v.u=uv.u0+v.u*(uv.u1-uv.u0);v.v=uv.v0+v.v*(uv.v1-uv.v0);}
}
Image haloImage(Image im){im.texture=im.halo;im.uv=im.haloUv;return im;}
void screenQuad(Vertex* out,Image im,float x,float y,float scale,float alpha,DWORD tint,float rotation){float r=x+im.width*scale,b=y+im.height*scale;DWORD color=(DWORD(std::clamp(alpha,0.f,1.f)*255)<<24)|(tint&0xffffff);Vertex v[4]={{x-.5f,y-.5f,0,1,color,0,0},{r-.5f,y-.5f,0,1,color,1,0},{x-.5f,b-.5f,0,1,color,0,1},{r-.5f,b-.5f,0,1,color,1,1}};if(rotation!=0){float cx=(x+r)*.5f,cy=(y+b)*.5f;for(auto& point:v){float dx=point.x-cx,dy=point.y-cy;point.x=cx+dx*std::cos(rotation)-dy*std::sin(rotation);point.y=cy+dx*std::sin(rotation)+dy*std::cos(rotation);}}appendQuad(out,v);remapUV(out,6,im.uv);}
thread_local uint64_t immediateIssued=0,immediateSubmitted=0;
void submitImmediate(IDirect3DDevice9* dev,IDirect3DTexture9* texture,const Vertex* vertices,unsigned count){
 if(!count)return;dev->SetTexture(0,texture);
 ++immediateIssued;
 if(checked(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,count*2,vertices,sizeof(Vertex)),6,"DrawPrimitiveUP")){++immediateSubmitted;if(!drewPixels){drewPixels=true;note("L4D2DangoMusic first textured draw submitted");}}
}
// Only merge adjacent draws of the same atlas page; preserve alpha ordering.
struct QuadBatch {
 IDirect3DDevice9* device=nullptr;IDirect3DTexture9* texture=nullptr;std::vector<Vertex> vertices;
 void flush(){if(!vertices.empty()){submitImmediate(device,texture,vertices.data(),unsigned(vertices.size()/6));vertices.clear();}texture=nullptr;}
} quadBatch;
struct BatchScope {
 explicit BatchScope(IDirect3DDevice9* dev){quadBatch.device=dev;}
 ~BatchScope(){try{quadBatch.flush();}catch(...){quadBatch.vertices.clear();quadBatch.texture=nullptr;}quadBatch.device=nullptr;}
};
void submitQuads(IDirect3DDevice9* dev,IDirect3DTexture9* texture,const Vertex* vertices,unsigned count){
 if(!count)return;
 if(quadBatch.device!=dev){submitImmediate(dev,texture,vertices,count);return;}
 if(quadBatch.texture!=texture||quadBatch.vertices.size()+size_t(count)*6>12288)quadBatch.flush();
 quadBatch.texture=texture;quadBatch.vertices.insert(quadBatch.vertices.end(),vertices,vertices+size_t(count)*6);
}
void draw(IDirect3DDevice9* dev,Image im,float x,float y,float scale,float alpha,DWORD tint=0xffffff,float rotation=0){if(!im.texture||alpha<=0)return;Vertex vertices[6];screenQuad(vertices,im,x,y,scale,alpha,tint,rotation);submitQuads(dev,im.texture,vertices,1);}
uint32_t lyricTint(size_t index,size_t count,double clock){return chroma::sample(cfg.textColor,cfg.accent,cfg.colorEffect,count>1?float(index)/float(count-1):.5f,clock,cfg.colorSpeed,cfg.colorAmount);}
void styled(IDirect3DDevice9* dev,Image im,float x,float y,float scale,float alpha,DWORD color,float rotation=0,float glowAmount=1,DWORD haloColor=0xffffffff){
 if(alpha<=.002f||!im.texture)return;
 if(cfg.glow&&cfg.glowStrength>0&&im.halo){auto glow=haloImage(im);draw(dev,glow,x,y,scale,alpha*std::min(1.f,cfg.glowStrength*2)*glowAmount,haloColor==0xffffffff?cfg.accent:haloColor,rotation);}
 Vertex vertices[30];unsigned count=0;
 if(cfg.outline){for(auto dx:{-1.f,1.f})for(auto dy:{-1.f,1.f})screenQuad(vertices+6*count++,im,x+dx*scale,y+dy*scale,scale,alpha*.8f,0x101018,rotation);}
 screenQuad(vertices+6*count++,im,x,y,scale,alpha,color,rotation);submitQuads(dev,im.texture,vertices,count);
}
// Next-sentence warmup is bounded by both misses and elapsed CPU time.
void warmNextGlyphs(IDirect3DDevice9* dev,const State& state,int index){
 if(index<0||index+1>=int(state.timeline.size()))return;
 struct Warm {std::string key;uint64_t generation=0,cacheGeneration=0;int index=-1;bool translated=false;size_t cursor=0;std::vector<std::string> glyphs;};
 static Warm warm;
 if(warm.key!=state.key||warm.generation!=state.generation||warm.cacheGeneration!=glyphCacheGeneration||warm.index!=index||warm.translated!=cfg.translation){
  warm={};warm.key=state.key;warm.generation=state.generation;warm.cacheGeneration=glyphCacheGeneration;warm.index=index;warm.translated=cfg.translation;
  const auto& line=state.timeline[index+1];
  auto append=[&](const std::string& text){auto units=dango::graphemes(text);for(size_t j=0;j<std::min<size_t>(units.size(),160);++j)warm.glyphs.push_back(std::move(units[j].text));};
  append(line.text);if(cfg.translation)append(line.translation);
 }
 if(warm.cursor>=warm.glyphs.size())return;
 const auto start=std::chrono::steady_clock::now();unsigned misses=0;
 while(warm.cursor<warm.glyphs.size()&&misses<2&&std::chrono::steady_clock::now()-start<std::chrono::microseconds(500)){
  const auto& glyph=warm.glyphs[warm.cursor++];
  if(!cache.count(glyph)){(void)image(dev,glyph);++misses;}
 }
}
struct PeakEntry {
 uint64_t leaseId=0;Line line;peak::Animation animation,translated;peak::VisibleAnimation motion,translationMotion;peak::Layout layout,translationLayout;int index,slot=0,exitLinger=0,exitFade=1;double born,retired=-1,lastPlaced;movement::Travel travel;visual::Smooth sizeMotion;bool world=true;uint64_t measureRevision=0;Vec3 anchor;uint32_t epoch;
 PeakEntry(const Line& l,int64_t next,int i,double tick,Vec3 point,uint32_t e):line(l),animation(l,next),translated(peak::translationAnimation(animation,l.translation,next)),motion(animation.glyphs.size()),translationMotion(translated.glyphs.size()),index(i),born(tick),lastPlaced(tick),anchor(point),epoch(e){}
};
std::vector<std::unique_ptr<PeakEntry>> worldPeakEntries,entityPeakEntries;float entityWidth=0,entityHeight=0;bool entityWorldMode=true;int peakIndex=-1;bool lastWorldMode=false;float lastWidth=0,lastHeight=0;
void peakFrame(IDirect3DDevice9* dev,const State& state,int at,int64_t song,bool world,const GameCameraFrame& camera,CameraPose pose,float width,float height,const Vec3* attached=nullptr,float attachmentSize=1,bool outgoingOnly=false){
 BatchScope batch(dev);
 auto& peakEntries=attached?entityPeakEntries:worldPeakEntries;auto& lifecycle=attached?entityLyricLifecycle:worldLyricLifecycle;
 auto& worldMode=attached?entityWorldMode:lastWorldMode;auto& oldWidth=attached?entityWidth:lastWidth;auto& oldHeight=attached?entityHeight:lastHeight;
 double clock=now()/1000.;
 bool contextChanged=worldMode!=world||oldWidth!=width||oldHeight!=height||(!peakEntries.empty()&&world&&peakEntries.back()->epoch!=camera.epoch);
 worldMode=world;oldWidth=width;oldHeight=height;
 if(contextChanged){lifecycle.reset();peakEntries.clear();}
 std::string text=at>=0?state.timeline[at].text:std::string{};
 // An attached target is a single subtitle surface: replace its current
 // sentence immediately instead of piling outgoing leases onto the same anchor.
 if(outgoingOnly)lifecycle.expire(clock);else lifecycle.update(state.key,at,text,clock,attached?0:cfg.lingerMs,attached?0:cfg.transition,false,attached?1:cfg.layout.lyricCount,attached!=nullptr);
 float previousSize=0;Vec3 previousPoint{};bool previousReady=false;for(auto it=peakEntries.rbegin();it!=peakEntries.rend();++it)if((*it)->retired<0){previousPoint=(*it)->travel.active?(*it)->travel.at(clock,cfg.moveMs/1000.f,cfg.moveCurve):(*it)->world?(*it)->anchor:Vec3{cfg.layout.lyrics[(*it)->slot].x,cfg.layout.lyrics[(*it)->slot].y,0};previousSize=(*it)->sizeMotion.value;previousReady=true;break;}
 peakEntries.erase(std::remove_if(peakEntries.begin(),peakEntries.end(),[&](auto& entry){return std::none_of(lifecycle.entries.begin(),lifecycle.entries.end(),[&](auto& lease){return lease.id==entry->leaseId;});}),peakEntries.end());
 for(auto& lease:lifecycle.entries){auto existing=std::find_if(peakEntries.begin(),peakEntries.end(),[&](auto& e){return e->leaseId==lease.id;});
 if(existing!=peakEntries.end()){(*existing)->retired=lease.retired;(*existing)->exitLinger=lease.lingerMs;(*existing)->exitFade=lease.fadeMs;continue;}
 auto& line=state.timeline[lease.index];auto next=lease.index+1<int(state.timeline.size())?state.timeline[lease.index+1].start:line.start+5000;
 auto entry=std::make_unique<PeakEntry>(line,next,lease.index,clock,world?(attached?*attached:anchors.current):Vec3{},camera.epoch);entry->leaseId=lease.id;entry->retired=lease.retired;entry->exitLinger=lease.lingerMs;entry->exitFade=lease.fadeMs;entry->slot=lease.slot;entry->world=world;
 if(world&&!attached&&cfg.keepAway){entry->anchor=peak::keepDistance(entry->anchor,pose,cfg.layout.lyrics[lease.slot].distance);if(lease.retired<0){anchors.slots.remember(lease.slot,entry->anchor);anchors.current=entry->anchor;}}
 auto position=attached?ComponentPosition{.5f,.44f,200,attachmentSize}:cfg.layout.lyrics[lease.slot];auto initial=screenComponent(position,width,height,cfg.size);if(world)worldComponent(camera,entry->anchor,position,width,height,cfg.worldHeight,cfg.size,initial);float maxPixels=width*cfg.width*cfg.lineWidthScale/std::max(initial.scale,.02f);
 entry->layout=peak::layout(entry->animation.glyphs,[&](const std::string& glyph){return image(dev,glyph).advance;},maxPixels/cfg.visual.originalSize,lyricLineHeight());entry->translationLayout=peak::layout(entry->translated.glyphs,[&](const std::string& glyph){return image(dev,glyph).advance;},maxPixels/cfg.visual.translationSize,lyricLineHeight());entry->measureRevision=layoutGeneration;if(cfg.visual.smoothScale&&previousSize>0){entry->sizeMotion.value=previousSize;entry->sizeMotion.last=clock-1./60.;}if(!attached&&cfg.lyricMove&&previousReady){Vec3 destination=world?entry->anchor:Vec3{position.x,position.y,0};entry->travel.begin(previousPoint,destination,clock);}peakEntries.push_back(std::move(entry));}
 visibleLyricIndex=at;
 for(size_t i=0;i<peakEntries.size();){auto& entry=*peakEntries[i];ExitFrame life;if(entry.retired>=0)life=exitFrame((clock-entry.retired)*1000,entry.exitLinger,entry.exitFade);
 if(life.done){peakEntries.erase(peakEntries.begin()+i);continue;}++i;
 auto position=attached?ComponentPosition{.5f,.44f,200,attachmentSize}:cfg.layout.lyrics[entry.slot];Placement place=screenComponent(position,width,height,cfg.size);
 if(!attached&&entry.travel.active){if(entry.retired<0)entry.travel.to=world?entry.anchor:Vec3{position.x,position.y,0};auto moving=entry.travel.at(clock,cfg.moveMs/1000.f,cfg.moveCurve);if(!world){place.x=moving.x*width;place.y=moving.y*height;}}
 if(world){if(attached){entry.anchor=*attached;}
 if(!attached&&entry.retired<0&&refreshWorldComponentAnchor(camera,pose,position,entry.anchor,cfg.reuseVisibleAnchor,cfg.reuseDistanceFactor,clock,entry.lastPlaced,cfg.reanchorMs)){anchors.slots.remember(entry.slot,entry.anchor);anchors.current=entry.anchor;}
 if(!attached&&cfg.keepAway){entry.anchor=peak::keepDistance(entry.anchor,pose,position.distance);if(entry.retired<0){anchors.slots.remember(entry.slot,entry.anchor);anchors.current=entry.anchor;}}if(!worldComponent(camera,(!attached&&entry.travel.active)?entry.travel.at(clock,cfg.moveMs/1000.f,cfg.moveCurve):entry.anchor,position,width,height,cfg.worldHeight,cfg.size,place))continue;}
 if(entry.measureRevision!=layoutGeneration){float maxPixels=width*cfg.width*cfg.lineWidthScale/std::max(place.scale,.02f);entry.layout=peak::layout(entry.animation.glyphs,[&](const std::string& glyph){return image(dev,glyph).advance;},maxPixels/cfg.visual.originalSize,lyricLineHeight());entry.translationLayout=peak::layout(entry.translated.glyphs,[&](const std::string& glyph){return image(dev,glyph).advance;},maxPixels/cfg.visual.translationSize,lyricLineHeight());entry.measureRevision=layoutGeneration;}
 float scale=entry.sizeMotion.sample(place.scale*cfg.size,clock,cfg.visual.smoothScale,cfg.visual.smoothMs)/cfg.size,center=place.x,top=place.y-entry.layout.height*scale*cfg.visual.originalSize*.5f;top+=visual::bobOffset(cfg.visual,clock,0)*height;
 top-=(cfg.visual.exit==0?life.lift:0)*(world?20.f*scale*cfg.size/cfg.worldHeight:height*.025f);
 auto drawLine=[&](const peak::Animation& animation,peak::VisibleAnimation& motion,const peak::Layout& layout,bool translated){
 float textScale=scale*(translated?cfg.visual.translationSize:cfg.visual.originalSize);float baseTop=translated?top+entry.layout.height*scale*cfg.visual.originalSize+cfg.visual.translationGap:top;
 for(const auto& glyph:layout.glyphs){auto frame=peak::revealFrame(motion,animation,glyph.index,song,clock,cfg.animationSpeed,cfg.progressiveReveal,!translated&&cfg.pop,!translated&&cfg.wiggle,cfg.wiggleFrequency,cfg.wiggleAmount,cfg.fallbackReveal);if(frame.alpha<=0)continue;frame.alpha*=visual::entrance(cfg.visual,motion,glyph.index,clock);
 if(!translated&&cfg.pop)frame.scale=1+(frame.scale-1)*cfg.visual.popStrength;
 float fraction=animation.glyphs.size()>1?float(glyph.index)/float(animation.glyphs.size()-1):0;auto exit=visual::retire(cfg.visual.exit,life.alpha,fraction,animation.textSeed+uint32_t(glyph.index)*257);auto tone=visual::shade(cfg.visual,animation,glyph.index,song,lyricTint(glyph.index,animation.glyphs.size(),clock),translated);
 auto im=image(dev,animation.glyphs[glyph.index].text);float size=textScale*frame.scale*exit.scale;
 float x=center+(glyph.x+glyph.width*.5f)*textScale+(frame.x+exit.x)*height/1080.f-im.width*size*.5f;
 float y=baseTop+(glyph.y+(translated?0:cfg.size*.5f))*textScale+(frame.y+exit.y)*height/1080.f-(translated?0:im.height*size*.5f);
 styled(dev,im,x,y,size,exit.alpha*frame.alpha*cfg.opacity*tone.alpha,tone.color,frame.rotation,tone.glow,translated&&!cfg.visual.translationFollow?cfg.visual.translationColor:cfg.accent);
 }};
 drawLine(entry.animation,entry.motion,entry.layout,false);
 if(cfg.translation&&!entry.line.translation.empty())drawLine(entry.translated,entry.translationMotion,entry.translationLayout,true);
 }
}
void drawPositionedText(IDirect3DDevice9* dev,const std::string& text,const ComponentPosition& position,const GameCameraFrame& camera,bool world,const CameraPose& pose,float width,float height,DWORD color,float maxWidth,const Vec3* fixed=nullptr,visual::Smooth* smooth=nullptr){
 if(text.empty())return;auto place=screenComponent(position,width,height,cfg.size);
 if(world){Vec3 anchor;if(fixed)anchor=*fixed;else if(!componentAnchor(camera,pose,position,anchor))return;if(!worldComponent(camera,anchor,position,width,height,cfg.worldHeight,cfg.size,place))return;}
 place.scale*=cfg.visual.metadataSize;if(smooth)place.scale=smooth->sample(place.scale*cfg.size,now()/1000.,cfg.visual.smoothScale,cfg.visual.smoothMs)/cfg.size;auto im=image(dev,text);float scale=std::min(place.scale,width*maxWidth/std::max(im.width,1));styled(dev,im,place.x-im.width*scale*.5f,place.y-im.height*scale*.5f,scale,cfg.opacity,color);
}
void drawPositionPreview(IDirect3DDevice9* dev,const GameCameraFrame& camera,bool world,const CameraPose& pose,float width,float height){
 static double started=0;static uint64_t generation=0;static std::shared_ptr<const Config> previous;static bool wasMoving=false;static std::array<peak::VisibleAnimation,MaxLyricSlots> motions,translationMotions;
 double clock=now()/1000.;bool moving=positionPreviewMotion.load();if(generation!=layoutGeneration||previous!=renderedSettings||moving!=wasMoving||clock-started>=3+std::max(.7,cfg.transition/1000.)){started=clock;generation=layoutGeneration;previous=renderedSettings;wasMoving=moving;for(auto& motion:motions)motion=peak::VisibleAnimation{};for(auto& motion:translationMotions)motion=peak::VisibleAnimation{};}
 int64_t song=int64_t((clock-started)*1000);
 drawPositionedText(dev,u8"歌名 · Song Title",cfg.layout.title,camera,world,pose,width,height,cfg.textColor,.7f);
 drawPositionedText(dev,u8"作者 · Artist",cfg.layout.artist,camera,world,pose,width,height,cfg.accent,.7f);
 for(int i=0;i<cfg.layout.lyricCount;++i){const auto& position=cfg.layout.lyrics[i];auto place=screenComponent(position,width,height,cfg.size);
 if(world){Vec3 anchor;if(!componentAnchor(camera,pose,position,anchor)||!worldComponent(camera,anchor,position,width,height,cfg.worldHeight,cfg.size,place))continue;}
 Line line;line.text=fontPreview.load()?(i%2?u8"夜空の星 · 한글 123":u8"晚风吹过 · 夜空の星 · 한글"):u8"歌词 "+std::to_string(i+1)+u8" · 这是一句预览歌词";line.translation=fontPreview.load()?"Aa Bb Cc 0123 - Font preview":"Translation preview · "+std::to_string(i+1);auto chars=graphemes(line.text);int ordinal=0;for(auto& ch:chars)if(!peak::blank(ch)){int64_t onset=int64_t(ordinal++)*180;line.words.push_back({onset,180,ch.text});}peak::Animation animation(line,4000);auto translated=peak::translationAnimation(animation,line.translation,4000);
 auto measure=[&](const std::string& glyph){return image(dev,glyph).advance;};float maxWidth=width*cfg.width*cfg.lineWidthScale/std::max(place.scale,.02f);auto layout=peak::layout(animation.glyphs,measure,maxWidth/cfg.visual.originalSize,lyricLineHeight());auto translatedLayout=peak::layout(translated.glyphs,measure,maxWidth/cfg.visual.translationSize,lyricLineHeight());
 float top=place.y-layout.height*place.scale*cfg.visual.originalSize*.5f+(moving?visual::bobOffset(cfg.visual,clock,0)*height:0);float life=moving&&song>=3000?exitFrame(double(song-3000),0,cfg.transition).alpha:1;
 auto previewLine=[&](const peak::Animation& text,peak::VisibleAnimation& motion,const peak::Layout& measured,bool tr){float textScale=place.scale*(tr?cfg.visual.translationSize:cfg.visual.originalSize);for(const auto& glyph:measured.glyphs){auto frame=moving?peak::revealFrame(motion,text,glyph.index,song,clock,cfg.animationSpeed,cfg.progressiveReveal,!tr&&cfg.pop,!tr&&cfg.wiggle,cfg.wiggleFrequency,cfg.wiggleAmount,cfg.fallbackReveal):peak::GlyphFrame{1,1,0,0,0};if(frame.alpha<=0)continue;if(moving)frame.alpha*=visual::entrance(cfg.visual,motion,glyph.index,clock);if(!tr&&cfg.pop)frame.scale=1+(frame.scale-1)*cfg.visual.popStrength;auto tone=visual::shade(cfg.visual,text,glyph.index,song,lyricTint(glyph.index,text.glyphs.size(),clock),tr);auto exit=visual::retire(cfg.visual.exit,life,text.glyphs.size()>1?float(glyph.index)/float(text.glyphs.size()-1):0,text.textSeed+uint32_t(glyph.index)*257);auto im=image(dev,text.glyphs[glyph.index].text);float size=textScale*frame.scale*exit.scale;float y=top+(tr?layout.height*place.scale*cfg.visual.originalSize+cfg.visual.translationGap:0)+(glyph.y+cfg.size*.5f)*textScale-im.height*size*.5f+(frame.y+exit.y)*height/1080.f;styled(dev,im,place.x+(glyph.x+glyph.width*.5f)*textScale-im.width*size*.5f+(frame.x+exit.x)*height/1080.f,y,size,cfg.opacity*frame.alpha*exit.alpha*tone.alpha,tone.color,frame.rotation,tone.glow,tr&&!cfg.visual.translationFollow?cfg.visual.translationColor:cfg.accent);}};
 previewLine(animation,motions[i],layout,false);if(moving||cfg.translation||fontPreview.load())previewLine(translated,translationMotions[i],translatedLayout,true);
 }
}
void drawSongInfo(IDirect3DDevice9* dev,const State& state,const GameCameraFrame& camera,bool valid,const CameraPose& pose,float width,float height){
 static std::string song;static Vec3 titleAnchor,artistAnchor;static visual::Smooth titleSize,artistSize;static uint32_t epoch=0;static int64_t placed=0;static std::shared_ptr<const Config> lastSettings;
 if(!cfg.showTitle&&!cfg.showArtist){song.clear();return;}if(state.key.empty())return;
 if(song!=state.key||epoch!=camera.epoch||!placed||(!lastSettings||visual::metadataAnchorChanged(*lastSettings,cfg))||(cfg.reanchorMs>0&&now()-placed>=cfg.reanchorMs)){song=state.key;epoch=camera.epoch;componentAnchor(camera,pose,cfg.layout.title,titleAnchor);componentAnchor(camera,pose,cfg.layout.artist,artistAnchor);placed=now();lastSettings=renderedSettings;}
 if(valid&&cfg.keepAway){titleAnchor=peak::keepDistance(titleAnchor,pose,cfg.layout.title.distance);artistAnchor=peak::keepDistance(artistAnchor,pose,cfg.layout.artist.distance);}
 auto limited=[](const std::string& text){std::string out;auto chars=graphemes(text);for(size_t i=0;i<std::min<size_t>(80,chars.size());++i)out+=chars[i].text;return out;};
 if(cfg.showTitle)drawPositionedText(dev,limited(state.title),cfg.layout.title,camera,valid,pose,width,height,cfg.textColor,.7f,&titleAnchor,&titleSize);
 if(cfg.showArtist)drawPositionedText(dev,limited(state.artist),cfg.layout.artist,camera,valid,pose,width,height,cfg.accent,.7f,&artistAnchor,&artistSize);
 if(!valid){song.clear();placed=0;}
}
bool wallVertices(Vertex* out,const wall::Panel& panel,const GameCameraFrame& camera,float width,float height,DWORD color,const CameraPose* validatedPose=nullptr){
 std::array<wall::Vertex,4> corners;if(!(validatedPose?wall::projectPanel(panel,camera,*validatedPose,width,height,corners):wall::projectPanel(panel,camera,width,height,corners)))return false;Vertex v[4];for(unsigned i=0;i<4;++i){auto& p=corners[i];v[i]={p.x-.5f,p.y-.5f,p.z,p.rhw,color,p.u,p.v};}appendQuad(out,v);return true;
}
void wallQuad(IDirect3DDevice9* dev,const wall::Panel& panel,const GameCameraFrame& camera,float width,float height,Image im,DWORD color){
 Vertex vertices[6];if(!wallVertices(vertices,panel,camera,width,height,color))return;
 if(im.texture){remapUV(vertices,6,im.uv);submitQuads(dev,im.texture,vertices,1);return;}
 if(quadBatch.device==dev)quadBatch.flush();
 dev->SetTexture(0,im.texture);if(!im.texture){dev->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);dev->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);}
 checked(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,2,vertices,sizeof(Vertex)),16,"Wall perspective quad");
 if(!im.texture){dev->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);dev->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);}
}
void wallText(IDirect3DDevice9* dev,const wall::Panel& panel,const GameCameraFrame& camera,float width,float height,const std::string& text,float vertical,float maxHeight,DWORD color){
 auto im=image(dev,text);if(!im.texture)return;auto face=panel;face.center=panel.center+panel.normal*.05f+panel.up*(panel.height*vertical);face.width=panel.width*.9f;face.height=face.width*im.height/std::max(im.width,1);if(face.height>panel.height*maxHeight){face.width*=panel.height*maxHeight/face.height;face.height=panel.height*maxHeight;}wallQuad(dev,face,camera,width,height,im,color);
}
struct WallSentence {
 peak::Animation original,translated;peak::VisibleAnimation originalMotion,translatedMotion;std::string title,artist;
 peak::Layout originalLayout,translationLayout;uint64_t layoutRevision=0;bool layoutReady=false;
 WallSentence(const Line& line,int64_t next,const State& state):original(line,next),translated(peak::translationAnimation(original,line.translation,next)),title(state.title),artist(state.artist){}
};
struct WallTextState {
 uint64_t suspendedAt=0;
 std::string key;uint64_t generation=0,session=1,serial=0,current=0,started=0;uint32_t epoch=0;int index=-1;wallscene::SentenceRoute route;
 std::map<uint64_t,std::unique_ptr<WallSentence>> texts;
 void reset(){suspendedAt=0;route={};key.clear();index=-1;current=0;texts.clear();++session;source_walls::submit({session,0,uint64_t(now()),epoch,false});}
 void select(const State& music,const PlaybackDisplayFrame& display,int at,const GameCameraFrame& camera){
 bool active=display.lyrics&&at>=0&&at<int(music.timeline.size())&&cfg.wallLiveLyrics;
 if(!active){if(index>=0)reset();source_walls::submit({session,0,uint64_t(now()),camera.epoch,false});return;}
 if(key!=music.key||generation!=music.generation||epoch!=camera.epoch){reset();key=music.key;generation=music.generation;epoch=camera.epoch;}
 if(index!=at){route={};index=at;current=++serial;started=uint64_t(now());const auto& line=music.timeline[at];auto next=at+1<int(music.timeline.size())?music.timeline[at+1].start:line.start+5000;texts[current]=std::make_unique<WallSentence>(line,next,music);}
 source_walls::submit({session,current,uint64_t(now()),camera.epoch,true,!route.fallback,started});
 }
} wallTextState;
void wallGlyphs(IDirect3DDevice9* dev,const wall::Panel& panel,const GameCameraFrame& camera,float width,float height,const peak::Animation& animation,peak::VisibleAnimation& motion,const peak::Layout& layout,float unit,float top,int64_t song,double clock,bool translated,float opacity=1,bool cinematicLayout=false){
 BatchScope batch(dev);
 for(const auto& glyph:layout.glyphs){auto frame=peak::revealFrame(motion,animation,glyph.index,song,clock,cfg.animationSpeed,cfg.progressiveReveal,!cinematicLayout&&!translated&&cfg.pop,!cinematicLayout&&!translated&&cfg.wiggle,cfg.wiggleFrequency,cfg.wiggleAmount,cfg.fallbackReveal);if(frame.alpha<=0)continue;frame.alpha*=visual::entrance(cfg.visual,motion,glyph.index,clock);
 if(!cinematicLayout&&!translated&&cfg.pop)frame.scale=1+(frame.scale-1)*cfg.visual.popStrength;
 auto im=image(dev,animation.glyphs[glyph.index].text);if(!im.texture)continue;auto face=panel;
 auto exit=visual::retire(cinematicLayout?0:cfg.visual.exit,opacity,animation.glyphs.size()>1?float(glyph.index)/float(animation.glyphs.size()-1):0,animation.textSeed+uint32_t(glyph.index)*257);
 auto tone=visual::shade(cfg.visual,animation,glyph.index,song,lyricTint(glyph.index,animation.glyphs.size(),clock),translated);
 face.center=panel.center+panel.right*((glyph.x+glyph.width*.5f+frame.x+exit.x)*unit)+panel.up*(top-(glyph.y+cfg.size*.5f+frame.y+exit.y)*unit+(!cinematicLayout?visual::bobOffset(cfg.visual,clock,0):0.f)*panel.height);
 face.width=im.width*unit*frame.scale*exit.scale;face.height=im.height*unit*frame.scale*exit.scale;
 float angle=frame.rotation;face.right=panel.right*std::cos(angle)+panel.up*std::sin(angle);face.up=panel.up*std::cos(angle)-panel.right*std::sin(angle);
 float alpha=std::clamp(cfg.opacity*frame.alpha*exit.alpha*tone.alpha,0.f,1.f);if(cfg.visual.wallEffects&&cfg.glow&&im.halo){auto halo=haloImage(im);wallQuad(dev,face,camera,width,height,halo,(DWORD(std::clamp(alpha*std::min(1.f,cfg.glowStrength*2)*tone.glow,0.f,1.f)*255)<<24)|(translated&&!cfg.visual.translationFollow?cfg.visual.translationColor:cfg.accent));}
 Vertex vertices[30];unsigned count=0;
 if(cfg.visual.wallEffects&&cfg.outline)for(float x:{-1.f,1.f})for(float y:{-1.f,1.f}){auto border=face;border.center=face.center+panel.right*(x*unit)+panel.up*(y*unit);if(wallVertices(vertices+6*count,border,camera,width,height,(DWORD(alpha*.8f*255)<<24)|0x101018))++count;}
 if(wallVertices(vertices+6*count,face,camera,width,height,(DWORD(alpha*255)<<24)|tone.color))++count;
 remapUV(vertices,count*6,im.uv);submitQuads(dev,im.texture,vertices,count);
 }
}

// Prepare local-space quads at Present using the existing glyph atlas/animation.
// Borrowed textures are used only before the next Present/Reset/cache trim.
std::atomic<bool> worldFollowPreview{false};
thread_local uint64_t worldFollowLastSubmitted=0;
thread_local compat::Recovery followRecovery;
thread_local bool followEarlyArmed=false;
thread_local uint64_t followPairBefore=0,followMissBefore=0,followStageBefore=0;
thread_local const char* followFailure="scene_or_depth_unavailable";
thread_local bool followNoDepthProjectionUnavailable=false;
void resetFollowRecovery(){followRecovery.reset();followEarlyArmed=false;followFailure="scene_or_depth_unavailable";}
void observeFollowFailure(){
 if(!followEarlyArmed)return;
 if(world_follow::fault.load()){followFailure="state_restore_failed";return;}
 if(source_scene::installed.load()){
  if(source_scene::surfaceCaptures.load()==followPairBefore&&source_scene::surfaceProbeMisses.load()>followMissBefore)followFailure="depth_pair_unavailable";
  else if(source_scene::stageConsumerCalls.load()>followStageBefore)followFailure="scene_draw_unavailable";
  else followFailure="scene_or_depth_unavailable";
 }else followFailure="compat_scene_unavailable";
}
thread_local const char* worldFollowEffective="idle";
thread_local const char* worldFollowReason="waiting";
thread_local bool worldFollowFallbackLogged=false,worldFollowLogActive=false,worldFollowCalibrated=false,worldFollowEverCalibrated=false;
// Snapshot the selected renderer during the active session. Source hooks
// are stopped before the final summary on level shutdown, so installed
// cannot be used to label the renderer retrospectively.
thread_local bool worldFollowSessionF7=false;
struct FollowWorldQuad {Image im;float x,y,w,h,angle;DWORD color;int slot;};
thread_local std::vector<Vertex> followWorldVertices;
struct FollowWorld {
 struct Entry {uint64_t lease=0;std::unique_ptr<WallSentence> text;};
 std::vector<Entry> entries;
 std::vector<FollowWorldQuad> quads;
 LyricLifecycle life;world_follow::Heading heading;
 std::shared_ptr<const Config> settingsRef;
 uint64_t generation=0,tick=0,sceneMatrices=0,rejectedMatrices=0,rebuiltMatrices=0,unavailableMatrices=0,auditChecks=0,auditResets=0;
 uint64_t projectedQuads=0,onscreenQuads=0,submittedQuads=0,geometryRejects=0,drawFailures=0,emptyDraws=0;
 float maxAuditXY=0,maxAuditZ=0;uint32_t epoch=0;
 bool ready=false,preview=false;int layout=-1;uint64_t revision=~uint64_t(0);
 void reset(){ready=false;quads.clear();entries.clear();life.reset();heading.reset();settingsRef.reset();layout=-1;}
 void clearPlan(){ready=false;preview=false;quads.clear();settingsRef.reset();}
 void releaseStorage(){reset();std::vector<FollowWorldQuad>().swap(quads);std::vector<Entry>().swap(entries);}
} followWorld;
// Non-owning and stack-scoped: only set during a validated F7 main-scene
// callback. Never publish borrowed glyph texture pointers to another thread.
thread_local const GameCameraFrame* f7DrawFrame=nullptr;
thread_local uint64_t f7DirectContexts=0,f7QueuedContexts=0,f7UnknownContexts=0;
// Compact production summary; precise provenance remains available at debug level.
// D3D9 command submission does not imply visible pixels after depth testing.
void worldFollowSummary(int level,const char* reason) noexcept {
 if(!logger||!plugin_log::allowed(level,plugin_log::debugEnabled()))return;
 try{
  const bool f7=worldFollowSessionF7;
  const std::string line=std::string("WorldFollow ")+reason+
   " backend="+(f7?"F7":"A2V-fallback")+
   " f7_capture="+std::to_string(source_scene::captures.load())+
   " f7_depth_pair="+std::to_string(source_scene::surfaceCaptures.load())+
   " f7_drawn="+std::to_string(source_scene::stageConsumerDrawn.load())+
   " f7_declined="+std::to_string(source_scene::stageConsumerDeclined.load())+
   " glyph_submitted="+std::to_string(followWorld.submittedQuads)+
   " glyph_on_screen="+std::to_string(followWorld.onscreenQuads)+
   " glyph_draw_fail="+std::to_string(followWorld.drawFailures)+
   " source_direct="+std::to_string(f7DirectContexts)+
   " source_queued="+std::to_string(f7QueuedContexts)+
   " source_unknown="+std::to_string(f7UnknownContexts)+
   " stage_target_fail="+std::to_string(world_follow::stageTargetRejected)+
   " stage_state_fail="+std::to_string(world_follow::stageStateRejected)+
   " stage_restore_fail="+std::to_string(world_follow::stageRestoreFailed);
  logger(level,line.c_str());
  if(plugin_log::debugEnabled()){
   const std::string detail=std::string("WorldFollow detail ")+reason+
    " primary="+std::to_string(source_scene::primaryViews.load())+
    " secondary="+std::to_string(source_scene::secondaryViews.load())+
    " probe_miss="+std::to_string(source_scene::surfaceProbeMisses.load())+
    " no_stage="+std::to_string(source_scene::noStage.load())+
    " camera_miss="+std::to_string(source_scene::cameraMismatch.load())+
    " rt_miss="+std::to_string(source_scene::rtMismatch.load())+
    " ds_miss="+std::to_string(source_scene::dsMismatch.load())+
    " depth_range_miss="+std::to_string(source_scene::depthRangeMismatch.load())+
    " f7_plan_reuse="+std::to_string(source_scene::planningReuses.load())+
    " f7_duplicate="+std::to_string(source_scene::duplicateStagesSkipped.load())+
    " format_fail="+std::to_string(world_follow::stageFormatRejected)+
    " stage_attempts="+std::to_string(world_follow::stageAttempts)+
    " draw_exceptions="+std::to_string(world_follow::drawExceptions)+
    " legacy_frames="+std::to_string(world_follow::frames)+
    " legacy_hits="+std::to_string(world_follow::hits)+
    " legacy_rebuilt="+std::to_string(followWorld.rebuiltMatrices)+
    " legacy_sampled="+std::to_string(depth_calibration::sampledFrames);
   logger(plugin_log::Debug,detail.c_str());
  }
 }catch(...){}
}
void publishWorldFollowRoute(const char* route,const char* reason){
 if(std::strcmp(worldFollowEffective,route)==0&&std::strcmp(worldFollowReason,reason)==0)return;
 worldFollowEffective=route;worldFollowReason=reason;
 if(logger){std::string msg=std::string("WorldFollow route requested=")+(cfg.worldFollowOcclusion?"occluded_world":"no_depth_world")+" effective="+route+" reason="+reason+" no_depth_enabled="+std::to_string(cfg.worldFollowNoDepthFallback)+" screen_enabled="+std::to_string(cfg.worldFollowFallback);logger(plugin_log::Info,msg.c_str());}
}
std::string worldFollowStatus(const Config& c){
 if(!c.worldFollow&&!worldFollowPreview.load())return u8"世界跟随未开启";
 const std::string_view route=worldFollowEffective,reason=worldFollowReason;
 if(route=="idle"&&reason=="no_demand")return u8"等待歌词";
 if(route=="idle"||route=="waiting")return u8"等待场景数据";
 if(route=="occluded_world")return reason=="submitted"?u8"真实遮挡：已提交绘制":u8"主场景提交状态未确认";
 std::string prefix=!c.worldFollowOcclusion?u8"真实遮挡已关闭":
  reason=="depth_pair_unavailable"?u8"场景深度配对失败":
  reason=="scene_draw_unavailable"?u8"主场景绘制不可用":
  reason=="state_restore_failed"?u8"渲染状态恢复失败":
  reason=="camera_unavailable"?u8"世界坐标不可用":
  reason=="world_projection_unavailable"?u8"世界投影不可用":u8"主场景或深度不可用";
 if(route=="no_depth_world")return prefix+u8"，当前：无遮挡世界跟随";
 if(route=="screen")return prefix+u8"，已回退至屏幕歌词";
 if(route=="ordinary_world")return prefix+u8"，已回退至普通世界歌词";

 if(route=="uncertain")return u8"绘制提交状态未确认，等待下一帧";
 return prefix+u8"，歌词渲染暂不可用";
}
void worldFollowLogStop() noexcept {if(worldFollowLogActive){worldFollowSummary(plugin_log::Info,"inactive");worldFollowLogActive=false;}worldFollowSessionF7=false;worldFollowCalibrated=worldFollowEverCalibrated=false;}
void worldFollowReset(){worldFollowLogStop();world_follow::release();followWorld.releaseStorage();std::vector<Vertex>().swap(followWorldVertices);resetFollowRecovery();worldFollowFallbackLogged=false;worldFollowEffective="idle";worldFollowReason="waiting";worldFollowLastSubmitted=followWorld.submittedQuads;}
void prepareFollowWorldSample(IDirect3DDevice9* dev,const GameCameraFrame& camera){
 auto& w=followWorld;w.clearPlan();if(!camera.active)return;
 if(w.epoch!=camera.epoch){w.reset();w.epoch=camera.epoch;}
 if(w.quads.capacity()<4096)w.quads.reserve(4096);if(followWorldVertices.capacity()<12288)followWorldVertices.reserve(12288);
 w.preview=worldFollowPreview.load();
 auto add=[&](const std::string& text,int slot,float y,float unit,DWORD color){auto im=image(dev,text);if(im.texture)w.quads.push_back({im,0,y,im.width*unit,im.height*unit,0,color,slot});};
 {float unit=std::max(8.f,cfg.worldHeight*1.6f)/std::max(float(cfg.size),1.f);add(u8"歌词 1 · 世界歌词",0,0,unit,0xfff7e1d7);if(cfg.worldFollowLayout!=0)add(u8"歌词 2 · 世界歌词",1,0,unit,0xfff7e1d7);if(cfg.translation){add("Translation",0,-16,unit*.72f,0xfff7e1d7);if(cfg.worldFollowLayout!=0)add("Translation",1,-16,unit*.72f,0xfff7e1d7);}}
 w.settingsRef=renderedSettings;w.tick=uint64_t(now());w.ready=true;
}
void prepareFollowWorld(IDirect3DDevice9* dev,const GameCameraFrame& camera,const State& state,const PlaybackDisplayFrame& display,int at,int64_t song,bool discontinuity){
 auto& w=followWorld;w.clearPlan();
 if(!display.lyrics||at<0||at>=int(state.timeline.size())||!camera.active){w.reset();return;}
 if(discontinuity||w.epoch!=camera.epoch||w.generation!=state.generation||w.layout!=cfg.worldFollowLayout||w.revision!=layoutGeneration||w.life.key!=state.key){w.reset();w.epoch=camera.epoch;w.generation=state.generation;w.layout=cfg.worldFollowLayout;w.revision=layoutGeneration;}
 const auto clock=now()/1000.;const int capacity=cfg.worldFollowLayout==0?1:2;
 // One entry per slot; outgoing lyric remains visible until fade or slot reuse.
 w.life.update(state.key,at,state.timeline[at].text,clock,cfg.lingerMs,cfg.transition,false,capacity,true);
 w.entries.erase(std::remove_if(w.entries.begin(),w.entries.end(),[&](const auto& e){return std::none_of(w.life.entries.begin(),w.life.entries.end(),[&](const auto& l){return l.id==e.lease;});}),w.entries.end());
 for(const auto& l:w.life.entries)if(std::none_of(w.entries.begin(),w.entries.end(),[&](const auto& e){return e.lease==l.id;})){
  if(l.index<0||l.index>=int(state.timeline.size()))continue;
  const auto& line=state.timeline[l.index];auto next=l.index+1<int(state.timeline.size())?state.timeline[l.index+1].start:line.start+5000;
  auto s=std::make_unique<WallSentence>(line,next,state);
  auto measure=[&](const std::string& g){return image(dev,g).advance;};
  const float maxPixels=cfg.size*(capacity==1?24.f:14.f)*cfg.lineWidthScale;
  s->originalLayout=peak::layout(s->original.glyphs,measure,maxPixels/cfg.visual.originalSize,lyricLineHeight());
  s->translationLayout=peak::layout(s->translated.glyphs,measure,maxPixels/cfg.visual.translationSize,lyricLineHeight());
  w.entries.push_back({l.id,std::move(s)});
 }
 if(w.quads.capacity()<4096)w.quads.reserve(4096);
 if(followWorldVertices.capacity()<12288)followWorldVertices.reserve(12288);
 const float panelWidth=cfg.worldFollowDistance*(capacity==1?1.10f:.58f);
 auto append=[&](Image im,float x,float y,float width,float height,float angle,float alpha,DWORD color,int slot){
  if(!im.texture||!std::isfinite(alpha)||alpha<=.002f||w.quads.size()>=4096)return;
  w.quads.push_back({im,x,y,width,height,angle,(DWORD(std::clamp(alpha,0.f,1.f)*255)<<24)|(color&0xffffff),slot});
 };
 for(auto& e:w.entries){
  auto l=std::find_if(w.life.entries.begin(),w.life.entries.end(),[&](const auto& a){return a.id==e.lease;});if(l==w.life.entries.end())continue;
  const auto fade=l->retired<0?ExitFrame{}:exitFrame((clock-l->retired)*1000,l->lingerMs,l->fadeMs);if(fade.done)continue;
  auto& s=*e.text;const auto& a=s.originalLayout;const auto& b=s.translationLayout;
  bool tr=cfg.translation&&!b.glyphs.empty();float widest=1;for(auto row:a.rows)widest=std::max(widest,row*cfg.visual.originalSize);if(tr)for(auto row:b.rows)widest=std::max(widest,row*cfg.visual.translationSize);
  float content=a.height*cfg.visual.originalSize+(tr?cfg.visual.translationGap+b.height*cfg.visual.translationSize:0);
  float unit=std::min({std::max(8.f,cfg.worldHeight*1.6f)/std::max(float(cfg.size),1.f),panelWidth*.9f/widest,48.f/std::max(content,1.f)});
  const float top=content*unit*.5f+visual::bobOffset(cfg.visual,clock,0)*48.f;
  auto line=[&](const peak::Animation& anim,peak::VisibleAnimation& motion,const peak::Layout& lay,bool translated,float y){
   const float scale=unit*(translated?cfg.visual.translationSize:cfg.visual.originalSize);
   for(const auto& g:lay.glyphs){
    auto frame=peak::revealFrame(motion,anim,g.index,song,clock,cfg.animationSpeed,cfg.progressiveReveal,!translated&&cfg.pop,!translated&&cfg.wiggle,cfg.wiggleFrequency,cfg.wiggleAmount,cfg.fallbackReveal);if(frame.alpha<=0)continue;
    frame.alpha*=visual::entrance(cfg.visual,motion,g.index,clock);if(!translated&&cfg.pop)frame.scale=1+(frame.scale-1)*cfg.visual.popStrength;
    auto ex=visual::retire(cfg.visual.exit,fade.alpha,anim.glyphs.size()>1?float(g.index)/float(anim.glyphs.size()-1):0,anim.textSeed+uint32_t(g.index)*257);
    auto tone=visual::shade(cfg.visual,anim,g.index,song,lyricTint(g.index,anim.glyphs.size(),clock),translated);auto im=image(dev,anim.glyphs[g.index].text);
    float x=(g.x+g.width*.5f+frame.x+ex.x)*scale,cy=y-(g.y+cfg.size*.5f+frame.y+ex.y)*scale;
    float sz=scale*frame.scale*ex.scale,alpha=frame.alpha*ex.alpha*cfg.opacity*tone.alpha;
    if(cfg.glow&&im.halo)append(haloImage(im),x,cy,im.width*sz,im.height*sz,frame.rotation,alpha*std::min(1.f,cfg.glowStrength*2)*tone.glow,translated&&!cfg.visual.translationFollow?cfg.visual.translationColor:cfg.accent,l->slot);
    if(cfg.outline)for(float dx:{-1.f,1.f})for(float dy:{-1.f,1.f})append(im,x+dx*scale,cy+dy*scale,im.width*sz,im.height*sz,frame.rotation,alpha*.8f,0x101018,l->slot);
    append(im,x,cy,im.width*sz,im.height*sz,frame.rotation,alpha,tone.color,l->slot);
   }
  };
  line(s.original,s.originalMotion,a,false,top);
  if(tr)line(s.translated,s.translatedMotion,b,true,top-(a.height*cfg.visual.originalSize+cfg.visual.translationGap)*unit);
 }
 auto metadata=[&](const std::string& text,bool show,float y,DWORD color,float size){
  if(!show||text.empty())return;auto im=image(dev,text);if(!im.texture)return;float unit=std::min(std::max(5.f,cfg.worldHeight*.85f)*size*cfg.visual.metadataSize/std::max(float(cfg.size),1.f),cfg.worldFollowDistance*.8f/std::max(float(im.width),1.f));append(im,0,y,im.width*unit,im.height*unit,0,cfg.opacity,color,-1);
 };
 metadata(state.title,cfg.showTitle,45,cfg.textColor,1);metadata(state.artist,cfg.showArtist,32,cfg.accent,.8f);
 w.settingsRef=renderedSettings;w.tick=uint64_t(now());w.ready=true;visibleLyricIndex=at;
}
// Reuse the exact same glyph quads, heading and panel geometry on both paths.
// Present already owns a guarded backbuffer transaction with depth disabled.
world_follow::Result submitFollowGeometry(IDirect3DDevice9* dev,unsigned width,unsigned height,
 const GameCameraFrame& frame,const CameraPose& correctedPose,const Config& config,bool early){
 using Result=world_follow::Result;auto& w=followWorld;
 // Geometry remains in world space; count submitted quads, not just passes.
 std::array<wall::Panel,3> panels{w.heading.panel(config.worldFollowLayout,0,config.worldFollowDistance,config.worldFollowTilt,config.worldFollowHeight,config.worldFollowX,config.worldFollowSpacing),w.heading.panel(config.worldFollowLayout,1,config.worldFollowDistance,config.worldFollowTilt,config.worldFollowHeight,config.worldFollowX,config.worldFollowSpacing),w.heading.panel(0,0,config.worldFollowDistance,0,config.worldFollowHeight,config.worldFollowX)};

 auto& vertices=followWorldVertices;vertices.clear();
 IDirect3DTexture9* texture=nullptr;bool ok=true;
 size_t submitted=0;bool mayHaveIssued=false;
 auto flush=[&](){
  if(vertices.empty())return;
  const size_t batchQuads=vertices.size()/6;
  const bool textureReady=ok&&SUCCEEDED(dev->SetTexture(0,texture));
  // An exception before this boundary has not submitted any primitives.
  if(textureReady){mayHaveIssued=true;if(early)world_follow::drawMayHaveIssued=true;}
  if(textureReady&&SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(vertices.size()/3),vertices.data(),sizeof(Vertex)))){
   submitted+=batchQuads;w.submittedQuads+=batchQuads;
  }else{ok=false;++w.drawFailures;}
  vertices.clear();
 };
 for(const auto& q:w.quads){
  const float scale=config.worldFollowSize;auto panel=panels[q.slot<0?2:std::clamp(q.slot,0,1)];panel.center=panel.center+panel.right*(q.x*scale)+panel.up*(q.y*scale);
  auto r=panel.right,u=panel.up;panel.right=r*std::cos(q.angle)+u*std::sin(q.angle);panel.up=u*std::cos(q.angle)-r*std::sin(q.angle);panel.width=q.w*scale;panel.height=q.h*scale;
  Vertex v[6];if(!wallVertices(v,panel,frame,float(width),float(height),q.color,&correctedPose)){
   ++w.geometryRejects;continue;
  }
  ++w.projectedQuads;
  if(world_follow::viewportOverlap(v,6,float(width),float(height)))++w.onscreenQuads;
  remapUV(v,6,q.im.uv);
  if(texture!=q.im.texture||vertices.size()+6>12288){flush();texture=q.im.texture;}
  if(!ok)break;vertices.insert(vertices.end(),v,v+6);
 }
 if(ok)flush();
 // Partial submission cannot be safely undone without a scene copy. Suppress
 // duplicate late lyrics even if a draw fails; log once and retry next frame.
 if(!ok)checked(E_FAIL,27,early?"WorldFollow early draw":"WorldFollow no-depth draw");
 // Successful setup and matrix validation are NOT evidence that a lyric was
 // submitted. On a fully clipped/rejected frame return Unavailable so the
 // caller can apply the user's existing fallback setting.
 if(!world_follow::submittedAny(submitted)){
  ++w.emptyDraws;
  // No primitive was submitted: this may be failed projection, not a
  // successfully hidden lyric. Permit the following screen/world fallback.
  if(!early&&ok&&!mayHaveIssued)followNoDepthProjectionUnavailable=true;
  return !early&&mayHaveIssued?Result::Handled:Result::Unavailable;
 }
 // If an earlier batch succeeded, do not double-submit after a later error.
 return Result::Handled;
}

world_follow::Result drawFollowNoDepth(IDirect3DDevice9* dev,unsigned width,unsigned height,const GameCameraFrame& frame){
 using Result=world_follow::Result;auto& w=followWorld;const auto tick=uint64_t(now());
 CameraPose pose{};followNoDepthProjectionUnavailable=false;
 if(!w.ready||w.quads.empty()||w.epoch!=frame.epoch||frame.width!=width||frame.height!=height||!usableCamera(frame,tick,pose))return Result::Unavailable;
 if(w.preview)w.heading.reset();
 if(!w.heading.update(frame,pose,tick,cfg.worldFollowMs))return Result::Unavailable;
 return submitFollowGeometry(dev,width,height,frame,pose,cfg,false);
}
world_follow::Result drawFollowWorld(IDirect3DDevice9* dev,unsigned width,unsigned height){
 // If this scene fails to verify, re-enable legacy sampling on the next
 // render invocation rather than silently relying on the old F7 snapshot.
 world_follow::noteSceneProjection(false);
 using Result=world_follow::Result;auto& w=followWorld;auto current=std::atomic_load(&settings);auto music=std::atomic_load(&snapshot);
 const auto tick=uint64_t(now());
 const bool sample=w.preview;
 // The native stage consumes the layout from the preceding Present.
 // Bound staleness to one slow frame, rather than rejecting valid lyrics at
 // <7 fps just because the old A2V path used a 150ms limit.
 const uint64_t planMaxAge=f7DrawFrame?500u:150u;
 if(!w.ready||current!=w.settingsRef||tick<w.tick||tick-w.tick>planMaxAge||
    w.preview!=worldFollowPreview.load())return Result::Unavailable;
 if(!sample&&(!current->enabled||!current->worldFollow||!playbackAvailability(*music,tick).lyrics||music->generation!=w.generation||positionPreview.load()||wallPositionPreview.load()||followPositionPreview.load()||source_walls::enabled.load()||(externalCameraActive.load()&&current->cinematicLyrics)))return Result::Unavailable;
 // F7 FIRST: use the native main-scene view+clip matrix pair when its
 // Source render serial, viewport, thread, D3D target and depth all agree.
 // Do not let an unrelated VEngineClient camera invalidation reject F7 before
 // it is even queried. The old global camera is a recovery path only.
 using namespace depth_calibration;
 const auto matrixTick=uint64_t(now());
 GameCameraFrame frame{},stage{};CameraPose pose{};
 const bool authoritative=f7DrawFrame!=nullptr||
  source_scene::get(dev,rtIdentity,dsIdentity,
                    source_camera::epoch,width,height,stage,matrixTick);
 if(f7DrawFrame)stage=*f7DrawFrame;
 if(authoritative){
  if(!source_scene_policy::adoptStage(frame,pose,stage))return Result::Unavailable;
 }else if(!source_camera::currentRenderFrame(frame,&pose)){
  return Result::Unavailable;
 }
 if(frame.epoch!=w.epoch||!cameraFrameFresh(frame,matrixTick)||
    frame.width!=width||frame.height!=height)return Result::Unavailable;
 ProjectionKey key{rtIdentity,dsIdentity,frame.epoch,width,height};
 if(authoritative){
  ++w.sceneMatrices;
 }else if(ambiguous||overflow){
  // Conflicting depth/target evidence is unsafe: never carry calibration
  // into a rendering context that cannot be identified.
  profile.reset();forceSample=true;++w.rejectedMatrices;return Result::Unavailable;
 }
 // Reuse a previously verified scene lens when the current shader sample
 // belongs to another rendering pass. Reconstruct from CURRENT Source camera.
 const bool sceneSample=!authoritative&&matched&&sceneCompatible(observed,frame.worldToClip,pose);
 if(!authoritative&&sceneSample){
  Matrix4 predicted{};if(profile.reconstruct(frame.worldToClip,pose,key,matrixTick,predicted)){
   auto error=compare(observed,predicted,pose);++w.auditChecks;w.maxAuditXY=std::max(w.maxAuditXY,error.xy);w.maxAuditZ=std::max(w.maxAuditZ,error.z);
   if(error.valid!=9||error.xy>.0005f||error.z>.0001f)++w.auditResets;
  }
  // A single invalid learn result does not erase the earlier success.
  const bool learned=profile.learn(frame.worldToClip,observed,pose,key,matrixTick,world_follow::frames);
  forceSample=!learned||!profile.ready(matrixTick);
  frame.worldToClip=observed;++w.sceneMatrices;
 }else if(!authoritative){
  Matrix4 rebuilt{};
  if(!profile.reconstruct(frame.worldToClip,pose,key,matrixTick,rebuilt)){
   forceSample=true;++w.unavailableMatrices;
   if(matched)++w.rejectedMatrices;
   return Result::Unavailable;
  }
  frame.worldToClip=rebuilt;++w.rebuiltMatrices;
  if(matched)++w.rejectedMatrices;
  // A cached success is safe for this *exact* target/FOV, so restore
  // normal low-frequency auditing instead of sampling every frame.
  forceSample=false;
 }
 // Validate the corrected matrix once, exactly as projectPanel previously did for every quad.
 CameraPose correctedPose;if(!cameraPose(frame,correctedPose))return Result::Unavailable;
 if(sample)w.heading.reset();
 if(!w.heading.update(frame,pose,matrixTick,current->worldFollowMs))return Result::Unavailable;
 // The live F7 scene matrix is now valid against the actual depth buffer.
 // Skip the expensive legacy cViewProj shader probes until that stops being true.
 world_follow::noteSceneProjection(authoritative);

 return submitFollowGeometry(dev,width,height,frame,correctedPose,*current,true);
}

// Verified F7 single-stage world-lyric renderer. Present owns glyph textures
// and layout; this callback only submits the prepared world quads.
// The real Source frame and depth buffer are checked before this entry.
bool drawF7Stage(IDirect3DDevice9* dev,const GameCameraFrame& frame) noexcept {
 try{
  if(!followEarlyArmed||!dev||!followWorld.ready||followWorld.quads.empty()||f7DrawFrame||
     world_follow::fault.load(std::memory_order_acquire)||
     source_camera::renderScope!=1)return false;
  const auto settingsNow=std::atomic_load(&settings);
  if(!settingsNow->worldFollowOcclusion||(!settingsNow->worldFollow&&!worldFollowPreview.load()))return false;
  if(frame.epoch!=followWorld.epoch)return false;
  // An engine-native RenderTriangle can enqueue owned geometry safely;
  // borrowed D3D9 glyph textures cannot be pushed through Source's queue.
  // The F7 D3D9 experiment is direct-context ONLY until a verified native
  // texture/mesh backend handles queued rendering without shared pointers.
  const auto context=f7_queue_guard::inspect();
  if(context==f7_queue_guard::Mode::Queued){++f7QueuedContexts;return false;}
  if(context!=f7_queue_guard::Mode::Direct){++f7UnknownContexts;return false;}
  ++f7DirectContexts;
  struct Scope {
   const GameCameraFrame*& slot;
   explicit Scope(const GameCameraFrame*& ref,const GameCameraFrame& frame)
     :slot(ref){slot=&frame;}
   ~Scope(){slot=nullptr;}
  } scoped(f7DrawFrame,frame);
  return world_follow::stageCandidate(dev,frame,&drawFollowWorld,
                                      settingsNow->worldFollowOcclusion);
 }catch(...){return false;}
}
void wallPositionedText(IDirect3DDevice9* dev,const wall::Panel& panel,const GameCameraFrame& camera,float width,float height,const std::string& text,const WallTextPosition& position,float maxHeight,DWORD color){
 auto im=image(dev,text);if(!im.texture)return;auto face=wallTextPanel(panel,position);face.width=panel.width*.9f*position.size*cfg.visual.metadataSize;face.height=face.width*im.height/std::max(im.width,1);
 if(face.height>panel.height*maxHeight*position.size*cfg.visual.metadataSize){face.width*=panel.height*maxHeight*position.size*cfg.visual.metadataSize/face.height;face.height=panel.height*maxHeight*position.size*cfg.visual.metadataSize;}wallQuad(dev,face,camera,width,height,im,color);
}
void drawWallContents(IDirect3DDevice9* dev,const wall::Panel& panel,const GameCameraFrame& camera,float width,float height,WallSentence& sentence,int64_t song,double clock,float opacity,bool preview=false,bool cinematicLayout=false){
 const WallTextLayout layout=cinematicLayout?WallTextLayout{}:cfg.wallLayout;
 auto limited=[](const std::string& text){std::string result;auto chars=graphemes(text);for(size_t i=0;i<std::min<size_t>(chars.size(),80);++i)result+=chars[i].text;return result;};
 if(preview||cfg.showTitle)wallPositionedText(dev,panel,camera,width,height,limited(sentence.title),layout.title,.12f,(DWORD(255*opacity)<<24)|(cfg.textColor&0xffffff));
 if(preview||cfg.showArtist)wallPositionedText(dev,panel,camera,width,height,limited(sentence.artist),layout.artist,.09f,(DWORD(255*opacity)<<24)|(cfg.accent&0xffffff));
 auto measure=[&](const std::string& text){return image(dev,text).advance;};float maxPixels=cfg.size*18.f*cfg.lineWidthScale;
 if(!sentence.layoutReady||sentence.layoutRevision!=layoutGeneration){sentence.originalLayout=peak::layout(sentence.original.glyphs,measure,maxPixels/cfg.visual.originalSize,lyricLineHeight());sentence.translationLayout=peak::layout(sentence.translated.glyphs,measure,maxPixels/cfg.visual.translationSize,lyricLineHeight());sentence.layoutRevision=layoutGeneration;sentence.layoutReady=true;}
 const auto& original=sentence.originalLayout;const auto& translation=sentence.translationLayout;
 bool showTranslation=(preview||cfg.translation)&&!translation.glyphs.empty();float widest=1;for(auto row:original.rows)widest=std::max(widest,row*cfg.visual.originalSize);if(showTranslation)for(auto row:translation.rows)widest=std::max(widest,row*cfg.visual.translationSize);
 float contentHeight=original.height*cfg.visual.originalSize+(showTranslation?cfg.visual.translationGap+translation.height*cfg.visual.translationSize:0);float unit=std::min(panel.width*.9f/widest,panel.height*.62f/std::max(contentHeight,1.f));unit=std::min(unit,panel.height*.27f/std::max(cfg.size,1))*layout.lyrics.size;
 auto face=wallTextPanel(panel,layout.lyrics);float top=contentHeight*unit*.5f;
 wallGlyphs(dev,face,camera,width,height,sentence.original,sentence.originalMotion,original,unit*cfg.visual.originalSize,top,song,clock,false,opacity,cinematicLayout);
 if(showTranslation)wallGlyphs(dev,face,camera,width,height,sentence.translated,sentence.translatedMotion,translation,unit*cfg.visual.translationSize,top-(original.height*cfg.visual.originalSize+cfg.visual.translationGap)*unit,song,clock,true,opacity,cinematicLayout);
}
// Rendering owns each lyric lease. A shot change, occlusion or failed projection
// may hide a spatial lease, but cannot turn it into a subtitle mid-sentence.
struct CinematicRenderState {
 struct Entry {uint64_t lease=0,shotSerial=0,groundSerial=0,groundHiddenSince=0;uint32_t actorHandle=0;cinematic::Style style=cinematic::Style::Orbit;cinematic::LyricMode mode=cinematic::LyricMode::Subtitle;bool dynamic=false;wall::Panel panel;std::unique_ptr<WallSentence> text;};
 LyricLifecycle life;std::vector<Entry> entries;cinematic::RenderActor actor;uint64_t generation=0;uint32_t epoch=0;
 void reset(){life.reset();entries.clear();actor.reset();generation=0;epoch=0;}
} cinematicRender;
void drawCinematicSubtitle(IDirect3DDevice9* dev,const Line& line,float width,float height,float opacity,float verticalOffset){
 auto drawLine=[&](const std::string& text,float y,float maxScale,DWORD color){
  auto im=image(dev,text);if(!im.texture)return;
  float scale=std::min(maxScale,width*.82f/std::max(im.width,1));
  styled(dev,im,(width-im.width*scale)*.5f,height*(y+verticalOffset)-im.height*scale*.5f,scale,cfg.opacity*opacity,color);
 };
 drawLine(line.text,.82f,1.15f,cfg.textColor);
 if(cfg.translation&&!line.translation.empty())drawLine(line.translation,.89f,.85f,cfg.accent);
}
void drawCinematicLyrics(IDirect3DDevice9* dev,const GameCameraFrame& camera,bool cameraGood,const CameraPose& pose,float width,float height,const State& music,const PlaybackDisplayFrame& display,int at){
 using Mode=cinematic::LyricMode;
 auto& state=cinematicRender;auto& life=state.life;auto& entries=state.entries;
 if(state.generation!=music.generation||state.epoch!=camera.epoch||life.key!=music.key){state.reset();state.generation=music.generation;state.epoch=camera.epoch;}
 if(!display.lyrics||at<0||at>=int(music.timeline.size()))return;
 const auto shot=std::atomic_load(&cinematicLyricShot);const auto tick=uint64_t(now());const double clock=tick/1000.;
 const bool ready=cameraGood&&shot->panels.ready&&shot->panels.epoch==camera.epoch&&tick>=shot->panels.tick&&tick-shot->panels.tick<=350&&shot->key==music.key&&shot->generation==music.generation;
 const bool visibilityFresh=ready&&tick>=shot->visibilityTick&&tick-shot->visibilityTick<=350&&shot->visibilityTick!=0;
 cinematic::Actor actor{};
 if(ready&&shot->dynamic&&shot->actor.ready)actor=state.actor.update(shot->actor,motionNow());else state.actor.reset();
 auto panel=[&](bool second){return shot->dynamic&&actor.ready?cinematic::freePanel(shot->style,actor,pose.eye,second):(second?shot->panels.second:shot->panels.first);};
 life.update(music.key,at,music.timeline[at].text,clock,cfg.lingerMs,cfg.transition,false,2,false);
 entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& e){return std::none_of(life.entries.begin(),life.entries.end(),[&](const auto& l){return l.id==e.lease;});}),entries.end());
 for(const auto& l:life.entries)if(l.retired<0&&std::none_of(entries.begin(),entries.end(),[&](const auto& e){return e.lease==l.id;})){
  const bool bird=ready&&shot->style==cinematic::Style::Bird;
  const auto ground=std::find_if(shot->ground.begin(),shot->ground.end(),[&](const auto& a){return a.index==l.index&&!a.expires;});
  // Source and Present may straddle a lyric boundary. Wait for placement.
  if(bird&&ground==shot->ground.end())continue;
  const bool first=bird?(ground->valid&&ground->visible&&wallscene::onScreen(ground->panel,camera,width,height)):visibilityFresh&&shot->firstVisible&&wallscene::onScreen(panel(false),camera,width,height);
  const bool second=!bird&&visibilityFresh&&shot->panels.hasSecond&&shot->secondVisible&&wallscene::onScreen(panel(true),camera,width,height);
  const auto mode=cinematic::chooseLyricMode(!bird&&shot->panels.hasSecond&&((at-shot->index)&1)!=0,first,second);
  CinematicRenderState::Entry entry;entry.lease=l.id;entry.mode=mode;entry.shotSerial=shot->panels.serial;entry.dynamic=shot->dynamic&&!bird;entry.style=shot->style;entry.actorHandle=shot->actor.handle;
  if(mode!=Mode::Subtitle){if(bird){entry.panel=ground->panel;entry.groundSerial=ground->serial;}else entry.panel=panel(mode==Mode::Second);const auto next=at+1<int(music.timeline.size())?music.timeline[at+1].start:music.timeline[at].start+5000;entry.text=std::make_unique<WallSentence>(music.timeline[at],next,music);}
  entries.push_back(std::move(entry));
  note(mode==Mode::Subtitle?"Cinematic lyrics: dedicated subtitle fallback (sentence locked)":"Cinematic lyrics: panel (sentence locked)");
 }
 const CinematicRenderState::Entry* current=nullptr;
 uint64_t newestOutgoingSubtitle=0;
 for(const auto& e:entries){
  auto l=std::find_if(life.entries.begin(),life.entries.end(),[&](const auto& x){return x.id==e.lease;});
  if(l==life.entries.end())continue;
  if(l->retired<0)current=&e;else if(e.mode==Mode::Subtitle)newestOutgoingSubtitle=std::max(newestOutgoingSubtitle,e.lease);
 }
 for(auto& e:entries){
  auto l=std::find_if(life.entries.begin(),life.entries.end(),[&](const auto& x){return x.id==e.lease;});if(l==life.entries.end()||l->index<0||l->index>=int(music.timeline.size()))continue;
  const auto fade=l->retired<0?ExitFrame{}:exitFrame((clock-l->retired)*1000,l->lingerMs,l->fadeMs);if(fade.done)continue;
  if(e.mode==Mode::Subtitle){
   // Keep the retiring subtitle in screen space; avoid stacking unbounded lines.
   if(l->retired>=0&&e.lease!=newestOutgoingSubtitle)continue;
   drawCinematicSubtitle(dev,music.timeline[l->index],width,height,fade.alpha,l->retired>=0&&current&&current->mode==Mode::Subtitle?-.15f:0.f);continue;
  }
  if(e.groundSerial){
   const auto anchor=std::find_if(shot->ground.begin(),shot->ground.end(),[&](const auto& a){return a.serial==e.groundSerial;});
   if(!cameraGood||shot->key!=music.key||shot->generation!=music.generation||anchor==shot->ground.end()||!anchor->visible||tick<anchor->visibleTick||tick-anchor->visibleTick>350||!wallscene::onScreen(e.panel,camera,width,height)){
    if(l->retired<0){
     if(!e.groundHiddenSince)e.groundHiddenSince=tick;
     // Only a sustained loss may downgrade this sentence; never return to
     // ground placement until the next sentence lease.
     if(tick>=e.groundHiddenSince+350){e.mode=Mode::Subtitle;e.groundSerial=0;e.text.reset();drawCinematicSubtitle(dev,music.timeline[l->index],width,height,fade.alpha,0.f);note("Bird lyrics: sustained occlusion, subtitle locked");}
    }
    continue;
   }
   e.groundHiddenSince=0;
   if(l->retired>=0&&current&&current->groundSerial&&length(current->panel.center-e.panel.center)<24.f)continue;
   drawWallContents(dev,e.panel,camera,width,height,*e.text,lyricPosition(display.position,cfg.demo?0:cfg.offset),clock,fade.alpha,false,true);continue;
  }
  const bool second=e.mode==Mode::Second;
  const bool compatible=ready&&(e.shotSerial==shot->panels.serial||(e.dynamic&&shot->dynamic&&e.style==shot->style&&e.actorHandle==shot->actor.handle));
  if(!compatible||!visibilityFresh||(second&&!shot->panels.hasSecond))continue;
  if(e.dynamic&&shot->dynamic&&actor.ready)e.panel=panel(second);
  // World occlusion still suppresses drawing, never changes the locked mode.
  if(!(second?shot->secondVisible:shot->firstVisible)||!wallscene::onScreen(e.panel,camera,width,height))continue;
  // A single physical panel cannot show two overlapping sentences.
  if(l->retired>=0&&current&&current->mode==e.mode&&(current->shotSerial==e.shotSerial||(current->dynamic&&e.dynamic&&current->style==e.style&&current->actorHandle==e.actorHandle)))continue;
  drawWallContents(dev,e.panel,camera,width,height,*e.text,lyricPosition(display.position,cfg.demo?0:cfg.offset),clock,fade.alpha,false,true);
 }
}
void drawWallLayoutPreview(IDirect3DDevice9* dev,GameCameraFrame camera,bool valid,const CameraPose& pose,float width,float height){
 CameraPose view=pose;if(!valid){camera.active=1;camera.epoch=1;camera.worldToView={0,-1,0,0,0,0,1,0,1,0,0,0,0,0,0,1};camera.worldToClip={0,-1,0,0,0,0,1,0,1.0001f,0,0,-1.0001f,1,0,0,0};if(!cameraPose(camera,view))return;}
 const float widths[]={80,120,180},heights[]={28,40,60};int size=std::clamp(cfg.wallSize,0,2);
 wall::Panel panel{anchorAt(view,200,60,0),view.forward*-1,view.right,view.up,widths[size],heights[size],camera.epoch};
 static auto sample=[](){Line line;line.text=u8"歌词 · Lyrics preview";line.translation=u8"翻译 · Translation";State state;state.title=u8"歌名 · Song Title";state.artist=u8"作者 · Artist";return std::make_unique<WallSentence>(line,5000,state);}();
 if(cfg.wallBackdrop)wallQuad(dev,panel,camera,width,height,Image{},0xb018202c);
 drawWallContents(dev,panel,camera,width,height,*sample,5000,now()/1000.,1,true);
}
bool drawWallExperiment(IDirect3DDevice9* dev,const GameCameraFrame& camera,float width,float height,const State& music,const PlaybackDisplayFrame& display,int at,bool outgoingOnly=false){
 if(outgoingOnly){if(wallTextState.texts.empty())return false;if(!wallTextState.suspendedAt)wallTextState.suspendedAt=uint64_t(now());source_walls::submit({wallTextState.session,wallTextState.current,uint64_t(now()),camera.epoch,false,false,wallTextState.started,true});}
 else{if(wallTextState.suspendedAt){wallTextState.suspendedAt=0;wallTextState.index=-1;wallTextState.route={};}wallTextState.select(music,display,at,camera);}auto state=std::atomic_load(&source_walls::snapshot);auto options=std::atomic_load(&source_walls::options);
 if(build::diagnostics&&cfg.wallDebug){auto message=state->tick?state->message:std::string("Waiting for Source callback: ")+source_camera::status();auto banner=image(dev,"WALL | F8: place | "+message+" | panels="+std::to_string(state->panels.size()));draw(dev,banner,16,16,std::min(.6f,width*.95f/std::max(banner.width,1)),1.f,0xffcc88);}
 bool live=cfg.wallLiveLyrics,currentVisible=false;uint64_t tick=uint64_t(now());
 bool assigned=state->epoch==camera.epoch&&tick>=state->tick&&tick-state->tick<=350&&std::any_of(state->panels.begin(),state->panels.end(),[&](const auto& item){return item.token==wallTextState.current&&item.session==wallTextState.session;});
 if(!outgoingOnly)wallTextState.route.choose(assigned,tick,wallTextState.started,cfg.wallFallback);
 if(!outgoingOnly&&wallTextState.route.fallback&&display.lyrics&&live)source_walls::submit({wallTextState.session,wallTextState.current,tick,camera.epoch,true,false,wallTextState.started});
 if(!usableCamera(camera,tick)||state->epoch!=camera.epoch||tick<state->tick||tick-state->tick>350||source_walls::clearRequested.load())return false;
 for(auto& item:state->panels){if(!item.visible||tick<item.visibleTick||tick-item.visibleTick>350)continue;const auto& panel=item.panel;
 WallSentence* sentence=nullptr;float opacity=1;
 if(live){if(!outgoingOnly&&wallTextState.route.fallback&&item.token==wallTextState.current)continue;auto text=wallTextState.texts.find(item.token);if(!display.lyrics||item.session!=wallTextState.session||text==wallTextState.texts.end())continue;sentence=text->second.get();auto fading=item;if(outgoingOnly&&fading.retired<0)fading.retired=int64_t(wallTextState.suspendedAt);opacity=wallscene::alpha(fading,tick,*options);if(opacity<=0)continue;}
 if(!wallscene::onScreen(panel,camera,width,height))continue;
 if(live&&item.token==wallTextState.current)currentVisible=true;
 if(cfg.wallBackdrop)wallQuad(dev,panel,camera,width,height,Image{},(DWORD(176*opacity)<<24)|0x18202c);
 if(build::diagnostics&&cfg.wallDebug)wallText(dev,panel,camera,width,height,"WALL PANEL "+std::to_string(item.id),.4f,.12f,(DWORD(255*opacity)<<24)|0x99ccff);
 if(!live){if(outgoingOnly)continue;wallText(dev,panel,camera,width,height,(cfg.wallSurface?u8"固定在地面上的歌词挂画":u8"固定在墙上的歌词挂画"),0,.54f,0xff000000u|(cfg.textColor&0xffffff));continue;}
 CameraPose textView;if(!cameraPose(camera,textView))continue;auto textPanel=wall::floorTextFacing(panel,textView,cfg.wallFloorFollow);
 drawWallContents(dev,textPanel,camera,width,height,*sentence,lyricPosition(display.position,cfg.demo?0:cfg.offset),now()/1000.,opacity);
 }
 // Keep payloads only for retained panels and the current pending sentence.
 for(auto it=wallTextState.texts.begin();it!=wallTextState.texts.end();){bool used=it->first==wallTextState.current||std::any_of(state->panels.begin(),state->panels.end(),[&](const auto& item){return item.session==wallTextState.session&&item.token==it->first;});if(!used)it=wallTextState.texts.erase(it);else ++it;}
 return currentVisible;
}
struct RenderResources {
 IDirect3DDevice9* owner=nullptr;IDirect3DStateBlock9* block=nullptr;D3DCAPS9 caps{};bool capsReady=false;
 void release(){if(block)block->Release();block=nullptr;owner=nullptr;capsReady=false;}
 bool prepare(IDirect3DDevice9* device){if(owner!=device){release();owner=device;}if(!capsReady){if(!checked(device->GetDeviceCaps(&caps),8,"GetDeviceCaps"))return false;capsReady=true;}if(!block&&!checked(device->CreateStateBlock(D3DSBT_ALL,&block),0,"CreateStateBlock"))return false;return true;}
};
RenderResources renderResources;
struct DrawGuard {
 IDirect3DDevice9* dev; IDirect3DStateBlock9* block=nullptr;
 IDirect3DSurface9 *target=nullptr,*depth=nullptr;
 IDirect3DSurface9* extra[3]={nullptr,nullptr,nullptr};unsigned extraCount=0;bool captured=false;bool scene=false;bool switchTarget=false;
 HRESULT& restored;D3DVIEWPORT9 viewport{};
 explicit DrawGuard(IDirect3DDevice9* d,HRESULT& status):dev(d),restored(status){}
 void check(HRESULT hr) noexcept{if(FAILED(hr)&&SUCCEEDED(restored))restored=hr;}
 ~DrawGuard(){
  if(scene)check(dev->EndScene());
  if(block&&captured){
   if(switchTarget)check(dev->SetDepthStencilSurface(nullptr));
   for(unsigned i=0;i<extraCount;++i)check(dev->SetRenderTarget(i+1,nullptr));
   if(switchTarget)check(dev->SetRenderTarget(0,target));
   for(unsigned i=0;i<extraCount;++i)check(dev->SetRenderTarget(i+1,extra[i]));
   if(switchTarget)check(dev->SetDepthStencilSurface(depth));check(block->Apply());check(dev->SetViewport(&viewport));
  }
  for(auto* surface:extra)if(surface)surface->Release();if(target)target->Release();if(depth)depth->Release();
 }
};
// Same playback validity rules as PlaybackDisplay::select, without
// mutating the render-thread display lifecycle or copying the timeline.
// Share a game-thread decision between the demand probe and frame listener.
runtime_demand::Source sourceDemand(){
 runtime_demand::Input i;
 const auto c=std::atomic_load(&settings);
 const auto follow=std::atomic_load(&followSettings);
 i.enabled=c->enabled;i.demo=c->demo;i.world=c->worldLyrics||c->worldFollow||worldFollowPreview.load();
 i.preview=positionPreview.load()||worldFollowPreview.load();i.wallPreview=wallPositionPreview.load();i.followPreview=followPositionPreview.load();
 i.sample=follow->sample;i.menu=nativeHud.isOpen();
 if(i.enabled&&!resetDisplayRevision.load()){
  const auto playback=playbackAvailability(*std::atomic_load(&snapshot),now());
  i.metadata=playback.metadata;i.lyrics=playback.lyrics;
 }
 i.autoConfigured=c->autoFollow.enabled&&!c->autoFollow.rules.empty();
 i.manualConfigured=follow->enabled&&follow->target.enabled;
 const auto& bridge=source_entities::gnomeBridge;
 // Do not lose an explicitly locked gnome when its entity identity migrates.
 i.continuity=i.enabled&&bridge.armed&&bridge.source==follow->target.handle&&bridge.epoch==follow->target.epoch;
 i.wall=source_walls::needsFrame(i.lyrics,build::diagnostics&&c->wallDebug);
 i.roster=!syncResetRequested.load()&&c->sync.enabled&&c->sync.discover&&!c->demo&&c->musicSource<=1;
 const bool armed=externalCameraTest.load(),active=externalCameraActive.load();
 i.external=runtime_demand::externalFrame(armed,active,uint64_t(now()),nextAfkIdlePoll.load());
 i.cinematic=active&&(c->cinematicStyle!=0||c->cinematicMixedMask!=0);
 i.inventory=source_entities::enabled.load()||source_entities::browseRequested.load();
 i.diagnostic=build::diagnostics&&(c->cameraDiagnostics||(i.enabled&&(c->debugOverlay||c->worldTestAnchor||c->wallDebug)));
 return runtime_demand::select(i);
}
thread_local runtime_demand::Source frameDemand;
bool cameraCaptureNeeded(){lifetime::Guard guard;if(!guard){frameDemand={};return false;}frameDemand=sourceDemand();return frameDemand.camera;}
struct RenderPlan {
 bool preview=false,wallMode=false,showNotice=false;
 unsigned path=0;
 int at=-1;int64_t position=-1;
 std::shared_ptr<const MenuNotice> notice;
 std::shared_ptr<const follow::Settings> followState;
 std::shared_ptr<const State> state;
 PlaybackDisplayFrame display;
};
bool prepareRender(IDirect3DDevice9* dev,const PresentInfo* present,RenderPlan& plan){
 if(!dev||!present)return false;
 auto& preview=plan.preview;preview=positionPreview.load()||wallPositionPreview.load();bool escapeDown=(GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0;if(preview&&!nativeHud.isOpen()&&escapeDown&&!escapeHeld){positionPreview=false;wallPositionPreview=false;preview=false;}escapeHeld=escapeDown;
 if(displayResetRequested.exchange(false)){cinematicRender.reset();worldPeakEntries.clear();entityPeakEntries.clear();worldLyricLifecycle.reset();entityLyricLifecycle.reset();wallTextState.reset();anchors.reset();entityTracker.reset();playbackCursor={};playbackDisplay={};peakIndex=-1;visibleLyricIndex=-1;++layoutGeneration;}
 auto currentSettings=std::atomic_load(&settings);
 const bool reloadFont=fontReloadRequested.exchange(false);
 if(renderedSettings!=currentSettings||reloadFont){
  if(renderedSettings!=currentSettings&&(!renderedSettings||cfg.worldFollow!=currentSettings->worldFollow||cfg.worldFollowOcclusion!=currentSettings->worldFollowOcclusion||cfg.worldFollowNoDepthFallback!=currentSettings->worldFollowNoDepthFallback||cfg.worldFollowFallback!=currentSettings->worldFollowFallback)){resetFollowRecovery();followWorld.reset();anchors.reset();world_follow::handled=false;}
  const bool fontChanged=reloadFont||!renderedSettings||cfg.size!=currentSettings->size||cfg.lyricFont!=currentSettings->lyricFont;
  const bool rasterChanged=fontChanged||cfg.glow!=currentSettings->glow||(cfg.glow&&cfg.glowRadius!=currentSettings->glowRadius);
  cfg=*currentSettings;
  if(rasterChanged)clearGlyphTextures();
  if(fontChanged)clearGlyphFont();
  ++layoutGeneration;renderedSettings=currentSettings;
 }
 auto& wallMode=plan.wallMode;wallMode=source_walls::enabled.load();
 auto& notice=plan.notice;notice=std::atomic_load(&menuNotice);
 auto& showNotice=plan.showNotice;const auto tick=uint64_t(now());showNotice=!notice->text.empty()&&tick>=notice->tick&&tick-notice->tick<2000;
 if(!cfg.enabled&&!preview&&!worldFollowPreview.load()&&!showNotice&&!nativeHud.isOpen()&&!followPositionPreview.load())return false;
 if(lastWallMode!=wallMode){if(!wallMode)wallTextState.reset();lastWallMode=wallMode;++layoutGeneration;}
 if(lastPositionPreview!=preview){wallTextState.reset();++layoutGeneration;worldPeakEntries.clear();worldLyricLifecycle.reset();anchors.reset();playbackCursor={};lastPositionPreview=preview;}
 auto& followState=plan.followState;followState=std::atomic_load(&followSettings);if(lastFollowRevision!=followState->revision){entityPeakEntries.clear();entityLyricLifecycle.reset();lastFollowRevision=followState->revision;}
 captureCamera(dev,present);
 const unsigned path=plan.path=present->is_swapchain_present?1:0;
 if(!presentLogged[path]){presentLogged[path]=true;note(std::string("L4D2DangoMusic first Present path=")+(path?"SwapChain":"Device")+(present->swap_chain?" current-chain=yes":" current-chain=no"));}
 try {trimGlyphCache();static const auto emptyState=std::make_shared<const State>();auto& state=plan.state;state=resetDisplayRevision.load()?emptyState:std::atomic_load(&snapshot);auto& display=plan.display;display=playbackDisplay.select(*state,now());
 if(display.reset){cinematicRender.reset();entityPeakEntries.clear();entityLyricLifecycle.reset();entityTracker.reset();wallTextState.reset();visibleLyricIndex=-1;++layoutGeneration;worldPeakEntries.clear();worldLyricLifecycle.reset();anchors.reset();playbackCursor={};}
 auto cursor=preview?ClockSelection{}:playbackCursor.select(state->key,display.position,state->playing);auto& position=plan.position;position=cursor.position;if(cursor.seek){cinematicRender.reset();entityPeakEntries.clear();entityLyricLifecycle.reset();entityTracker.reset();wallTextState.reset();worldPeakEntries.clear();worldLyricLifecycle.reset();anchors.reset();}if(cursor.seek)followWorld.reset();plan.at=position<0?-1:indexAt(state->timeline,lyricPosition(position,cfg.demo?0:cfg.offset));
 // Fixed wall panels and diagnostics can draw without playback. Keep the
 // original wall path while live lyrics are present; no D3D work otherwise.
 const bool wallPixels=wallMode&&(!cfg.wallLiveLyrics||display.lyrics||(build::diagnostics&&cfg.wallDebug));
 if(wallMode&&!wallPixels&&wallTextState.index>=0)wallTextState.reset();
 return preview||worldFollowPreview.load()||followPositionPreview.load()||showNotice||nativeHud.isOpen()||
   (cfg.enabled&&(cfg.demo||wallPixels||display.metadata||display.lyrics||followState->sample||
    (build::diagnostics&&(cfg.debugOverlay||cfg.worldTestAnchor||cfg.wallDebug))));
 }catch(...){if(logger)logger(LDB_HOST_LOG_ERROR,"Lyric render preparation failed");return false;}
}
HRESULT render(IDirect3DDevice9* dev,const RenderPlan& plan,IDirect3DSurface9* back,const D3DSURFACE_DESC& desc){
 const auto& state=plan.state;const auto& display=plan.display;const auto& notice=plan.notice;const auto& followState=plan.followState;
 const bool preview=plan.preview,wallMode=plan.wallMode,showNotice=plan.showNotice;
 const auto path=plan.path;const auto at=plan.at;const auto position=plan.position;
 HRESULT restoration=S_OK,result=E_FAIL;
 try {result=[&]()->HRESULT {std::string text=at<0?state->message:state->timeline[at].text;
 DrawGuard guard(dev,restoration);auto& target=guard.target;auto& depth=guard.depth;auto& block=guard.block;
 if(!renderResources.prepare(dev)||!renderResources.block||!checked(renderResources.block->Capture(),0,"CaptureStateBlock"))return S_FALSE;
 block=renderResources.block;
 if(!back||!checked(dev->GetRenderTarget(0,&target),1,"GetRenderTarget")||!target||FAILED(dev->GetViewport(&guard.viewport)))return S_FALSE;
 // With the backbuffer already bound, leave its depth attachment untouched.
 guard.switchTarget=target!=back;
 if(guard.switchTarget){auto depthResult=dev->GetDepthStencilSurface(&depth);if(FAILED(depthResult)&&depthResult!=D3DERR_NOTFOUND)return S_FALSE;}
 guard.extraCount=std::max(1u,std::min<unsigned>(renderResources.caps.NumSimultaneousRTs,4))-1;
 for(unsigned i=0;i<guard.extraCount;++i){auto hr=dev->GetRenderTarget(i+1,&guard.extra[i]);if(FAILED(hr)&&hr!=D3DERR_NOTFOUND)return S_FALSE;}guard.captured=true;
 // The supplied chain is borrowed. Only GetBackBuffer's returned reference is released.
 if(back){if(guard.switchTarget&&FAILED(dev->SetDepthStencilSurface(nullptr)))return E_FAIL;for(unsigned i=0;i<guard.extraCount;++i)if(FAILED(dev->SetRenderTarget(i+1,nullptr)))return E_FAIL;if(guard.switchTarget&&!checked(dev->SetRenderTarget(0,back),3,"SetRenderTarget"))return E_FAIL;D3DVIEWPORT9 vp{0,0,desc.Width,desc.Height,0,1};if(!checked(dev->SetViewport(&vp),10,"SetViewport"))return E_FAIL;
 if(!checked(dev->BeginScene(),4,"BeginScene"))return E_FAIL;{guard.scene=true;
 dev->SetVertexShader(nullptr);dev->SetPixelShader(nullptr);dev->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
 dev->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);dev->SetRenderState(D3DRS_ZENABLE,FALSE);dev->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);dev->SetRenderState(D3DRS_LIGHTING,FALSE);dev->SetRenderState(D3DRS_FOGENABLE,FALSE);dev->SetRenderState(D3DRS_STENCILENABLE,FALSE);dev->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);dev->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);dev->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);dev->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);dev->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);dev->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);dev->SetRenderState(D3DRS_COLORWRITEENABLE,15);dev->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);
 for(auto stage:{D3DTSS_COLOROP,D3DTSS_ALPHAOP})dev->SetTextureStageState(0,stage,D3DTOP_MODULATE);
 dev->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);dev->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);dev->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);dev->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);dev->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);dev->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);dev->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);dev->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
 dev->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);dev->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);dev->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);dev->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);dev->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
 if(cfg.enabled&&cfg.demo&&!preview&&!wallMode){auto banner=image(dev,"L4D2DangoMusic 1.2.3-rc1 DEMO - "+std::string(path?"SwapChain":"Device"));draw(dev,banner,16,16,std::min(1.f,desc.Width*.9f/std::max(banner.width,1)),1.f);}
 auto camera=std::atomic_load(&source_camera::snapshot);const auto& gameFrame=*camera;CameraPose pose;
 bool cameraGood=usableCamera(gameFrame,now(),pose);bool cameraValid=cfg.worldLyrics&&cameraGood;
 auto chosenFrame=std::atomic_load(&source_entities::followSnapshot);auto chosenRequest=followState->target;follow::Pose chosen;bool automaticChosen=false;
 if(followState->enabled&&chosenRequest.enabled)chosen=follow::resolve(*chosenFrame,chosenRequest,gameFrame.epoch,uint64_t(now()));
 if(chosen.ready){auto actor=follow::find(*chosenFrame,follow::effectiveHandle(*chosenFrame,chosenRequest));if(actor&&!autofollow::alive(*actor))chosen.ready=false;}
 if(!chosen.ready&&cfg.autoFollow.enabled){auto automatic=std::atomic_load(&source_entities::automaticRequest);chosenRequest=*automatic;chosenFrame=std::atomic_load(&source_entities::automaticSnapshot);chosen=follow::resolve(*chosenFrame,chosenRequest,gameFrame.epoch,uint64_t(now()));if(!chosen.ready){auto full=std::atomic_load(&source_entities::snapshot);if(full->epoch==gameFrame.epoch&&uint64_t(now())>=full->tick&&uint64_t(now())-full->tick<=600&&automatic->enabled){chosen=follow::pose(*full,automatic->handle);chosenFrame=full;}}automaticChosen=chosen.ready;}
 if(chosen.ready){auto actor=follow::find(*chosenFrame,follow::effectiveHandle(*chosenFrame,chosenRequest));if(actor&&!autofollow::alive(*actor))chosen.ready=false;}
 bool entityValid=cameraGood&&chosen.ready;const bool cinematicRoute=externalCameraActive.load()&&cfg.cinematicLyrics&&!preview;const bool worldSample=worldFollowPreview.load();const bool followRoute=worldSample||(cfg.enabled&&cfg.worldFollow&&!preview&&!followPositionPreview.load()&&!cinematicRoute&&!wallMode);
 // A verified F7 snapshot may supply a camera for lyric layout when the
 // old global camera is unavailable. Actual drawing validates the live RT/DS.
 GameCameraFrame f7PlanCamera{};
 const bool f7Plan=followRoute&&cfg.worldFollowOcclusion&&
  source_scene::planningFrame(f7PlanCamera,source_camera::epoch,
                               unsigned(desc.Width),unsigned(desc.Height),uint64_t(now()));
 const GameCameraFrame& followPlanCamera=f7Plan?f7PlanCamera:gameFrame;
 if(!followRoute){followWorld.releaseStorage();if(followWorldVertices.capacity())std::vector<Vertex>().swap(followWorldVertices);resetFollowRecovery();worldFollowFallbackLogged=false;worldFollowLastSubmitted=followWorld.submittedQuads;publishWorldFollowRoute("idle","waiting");}int route=followRoute?4:cinematicRoute?3:entityValid?2:wallMode?1:0;static int previousRoute=0;bool worldDrawn=false;
 if((route==3)!=(previousRoute==3)){cinematicRender.reset();worldPeakEntries.clear();worldLyricLifecycle.reset();entityPeakEntries.clear();entityLyricLifecycle.reset();entityTracker.reset();wallTextState.reset();anchors.reset();++layoutGeneration;}
 if(route!=previousRoute&&(route==4||previousRoute==4)){anchors.reset();worldPeakEntries.clear();worldLyricLifecycle.reset();}
 if(!preview&&route!=previousRoute){note(std::string("Lyric route: ")+(route==3?"cinematic":route==4?"world-follow":route==2?"entity":route==1?"wall":"world"));if(previousRoute==0)worldLyricLifecycle.retire(now()/1000.,cfg.lingerMs,cfg.transition);if(route!=2){entityPeakEntries.clear();entityLyricLifecycle.reset();entityTracker.reset();}previousRoute=route;}
 if(cfg.enabled&&cfg.worldLyrics&&build::diagnostics&&cfg.debugOverlay&&!preview&&!wallMode){auto status=image(dev,cameraValid?std::string("GAME CAMERA: ACTIVE"):std::string("GAME CAMERA: ")+source_camera::status()+" - screen fallback");draw(dev,status,16,cfg.demo?64.f:16.f,std::min(.65f,desc.Width*.9f/std::max(status.width,1)),.8f,cameraValid?0x99ffbb:0xffcc88);}
 if(followRoute){
  worldDrawn=true;
  if(worldSample)prepareFollowWorldSample(dev,followPlanCamera);
  else prepareFollowWorld(dev,followPlanCamera,*state,display,at,lyricPosition(position,cfg.demo?0:cfg.offset),display.reset);
  const bool demand=worldSample||display.metadata||(display.lyrics&&at>=0);
  // Metadata-only playback has no primary world geometry. It must not wait
  // 500 ms for a depth draw that was never scheduled.
  const bool primaryDemand=worldSample||(display.lyrics&&at>=0);
  const auto tick=uint64_t(now());
  const bool earlyHandled=cfg.worldFollowOcclusion&&primaryDemand&&world_follow::handled;
  const bool earlySubmitted=earlyHandled&&followWorld.submittedQuads>worldFollowLastSubmitted&&!world_follow::fault.load();
  if(cfg.worldFollowOcclusion&&primaryDemand&&!earlySubmitted)observeFollowFailure();
  const bool fallback=followRecovery.observe(tick,cfg.worldFollowOcclusion,primaryDemand,followEarlyArmed,earlySubmitted,world_follow::fault.load());
  const bool holdForPrimary=cfg.worldFollowOcclusion&&primaryDemand&&followWorld.ready&&!fallback;
  const char* reason=cfg.worldFollowOcclusion?followFailure:"occlusion_disabled";
  auto classic=[&](bool world)->compat::Submission{
   const auto issued=immediateIssued,submitted=immediateSubmitted;
   if(worldSample)drawPositionPreview(dev,gameFrame,world,pose,float(desc.Width),float(desc.Height));
   else{
    if(world)anchors.update(gameFrame,pose,state->key,at);
    if(display.metadata)drawSongInfo(dev,*state,gameFrame,world,pose,float(desc.Width),float(desc.Height));
    if(display.lyrics)peakFrame(dev,*state,at,lyricPosition(position,cfg.demo?0:cfg.offset),world,gameFrame,pose,float(desc.Width),float(desc.Height));
   }
   return immediateSubmitted>submitted?compat::Submission::Submitted:
          immediateIssued>issued?compat::Submission::Uncertain:compat::Submission::Unavailable;
  };
  const auto allowed=compat::permissions(cfg.worldFollowOcclusion,cfg.worldFollowNoDepthFallback,cfg.worldFollowFallback,primaryDemand,cameraGood);
  const auto selected=compat::dispatch(demand,earlyHandled,earlySubmitted,holdForPrimary,
   allowed.noDepth,allowed.screen,allowed.ordinary,
   [&]{
    const auto before=followWorld.submittedQuads;
    const auto &cameraForFallback=f7Plan?followPlanCamera:gameFrame;
    auto r=drawFollowNoDepth(dev,unsigned(desc.Width),unsigned(desc.Height),cameraForFallback);
    if(r==world_follow::Result::Handled)return followWorld.submittedQuads>before?
       compat::Submission::Submitted:compat::Submission::Uncertain;
    if(!cameraGood&&!f7Plan)reason="camera_unavailable";
    else if(followNoDepthProjectionUnavailable)reason="world_projection_unavailable";
    return compat::Submission::Unavailable;
   },
   [&]{return classic(false);},
   [&]{return classic(true);});
  switch(selected){
   case compat::Route::Idle:publishWorldFollowRoute("idle","no_demand");break;
   case compat::Route::Primary:publishWorldFollowRoute("occluded_world","submitted");break;
   case compat::Route::Waiting:publishWorldFollowRoute("waiting","scene_or_depth_pending");break;
   case compat::Route::NoDepthWorld:publishWorldFollowRoute("no_depth_world",reason);break;
   case compat::Route::Screen:publishWorldFollowRoute("screen",reason);break;
   case compat::Route::OrdinaryWorld:publishWorldFollowRoute("ordinary_world",reason);break;
   case compat::Route::Uncertain:publishWorldFollowRoute("uncertain","submission_uncertain");break;
   case compat::Route::Unavailable:publishWorldFollowRoute("unavailable",reason);break;
  }
  if(selected==compat::Route::Primary||selected==compat::Route::NoDepthWorld){
   worldPeakEntries.clear();worldLyricLifecycle.reset();
  }
  worldFollowLastSubmitted=followWorld.submittedQuads;
 }
 else if(!cfg.enabled&&!preview&&!followPositionPreview.load()){}
 else if(preview){if(wallPositionPreview.load())drawWallLayoutPreview(dev,gameFrame,cameraGood,pose,float(desc.Width),float(desc.Height));else drawPositionPreview(dev,gameFrame,cameraValid&&!fontPreview.load(),pose,float(desc.Width),float(desc.Height));}
 else if(cinematicRoute){
  drawCinematicLyrics(dev,gameFrame,cameraGood,pose,float(desc.Width),float(desc.Height),*state,display,at);
 }
 else if(entityValid){
 auto id=follow::effectiveHandle(*chosenFrame,chosenRequest);auto record=follow::find(*chosenFrame,id);auto raw=follow::anchor(chosen,*followState);if(automaticChosen&&record)raw.z+=autofollow::headLift(*record);auto target=entityTracker.select(raw,gameFrame.epoch,id,now()/1000.,cfg.entitySmooth,cfg.moveMs/1000.f,cfg.moveCurve);target.z+=follow::bobOffset(*followState,now()/1000.);
 if(followState->sample||followPositionPreview.load()){entityPeakEntries.clear();entityLyricLifecycle.reset();auto label=followPositionPreview.load()?std::string(u8"歌词 1 · 实体位置预览"):std::string(u8"实体持续跟随歌词 · ")+(record?record->className:std::string{});Placement marker;if(projectAnchor(gameFrame,target,float(desc.Width),float(desc.Height),cfg.worldHeight*followState->size,cfg.size,marker)){auto im=image(dev,label);float scale=marker.scale;styled(dev,im,marker.x-im.width*scale*.5f,marker.y-im.height*scale*.5f,scale,cfg.opacity,cfg.textColor);if(followPositionPreview.load()){auto translated=image(dev,u8"歌词翻译 · Translation");float ts=scale*.72f;styled(dev,translated,marker.x-translated.width*ts*.5f,marker.y+im.height*scale*.5f+8,ts,cfg.opacity,cfg.textColor);}}}
 else if(display.lyrics)peakFrame(dev,*state,at,lyricPosition(position,cfg.demo?0:cfg.offset),true,gameFrame,pose,float(desc.Width),float(desc.Height),&target,followState->size);
 else{entityPeakEntries.clear();entityLyricLifecycle.reset();}
 }
 else if(wallMode){drawWallExperiment(dev,gameFrame,float(desc.Width),float(desc.Height),*state,display,at);
 if(cfg.wallLiveLyrics&&display.lyrics&&wallTextState.route.fallback){worldDrawn=true;if(cameraGood)anchors.update(gameFrame,pose,state->key,at);else anchors.reset();peakFrame(dev,*state,at,lyricPosition(position,cfg.demo?0:cfg.offset),cameraGood,gameFrame,pose,float(desc.Width),float(desc.Height));}
 else if(!display.lyrics){worldPeakEntries.clear();worldLyricLifecycle.reset();}}

 else {
 if(!cameraValid)anchors.reset();else anchors.update(gameFrame,pose,state->key,at);
 if(build::diagnostics&&cameraValid&&cfg.worldTestAnchor){Placement test;if(projectAnchor(gameFrame,anchors.test,float(desc.Width),float(desc.Height),cfg.worldHeight,cfg.size,test)){auto im=image(dev,"WORLD ANCHOR +");styled(dev,im,test.x-im.width*test.scale*.5f,test.y,test.scale,.9f,0x99ffbb);}}
 if(display.metadata)drawSongInfo(dev,*state,gameFrame,cameraValid,pose,float(desc.Width),float(desc.Height));
 if(display.lyrics){worldDrawn=true;peakFrame(dev,*state,at,lyricPosition(position,cfg.demo?0:cfg.offset),cameraValid,gameFrame,pose,float(desc.Width),float(desc.Height));}
 if(at<0&&build::diagnostics&&cfg.debugOverlay){auto im=image(dev,text);styled(dev,im,16,96,.65f,.7f,cfg.textColor);}
 }
 if(!preview&&!cinematicRoute&&!followRoute&&display.lyrics){if(!worldDrawn&&!worldPeakEntries.empty()){worldLyricLifecycle.retire(now()/1000.,cfg.lingerMs,cfg.transition);peakFrame(dev,*state,-1,lyricPosition(position,cfg.demo?0:cfg.offset),lastWorldMode,gameFrame,pose,float(desc.Width),float(desc.Height),nullptr,1,true);}if(route!=1&&!wallTextState.texts.empty())drawWallExperiment(dev,gameFrame,float(desc.Width),float(desc.Height),*state,display,at,true);}
 if(showNotice&&!nativeHud.isOpen()){auto im=image(dev,notice->text);float scale=std::min(.65f,desc.Width*.8f/std::max(im.width,1));draw(dev,im,(desc.Width-im.width*scale)*.5f,desc.Height*.88f,scale,1,0x99ffcc);}
 if(display.lyrics&&!preview&&!nativeHud.isOpen())warmNextGlyphs(dev,*state,at);
 nativeHud.frame(dev,float(desc.Width),float(desc.Height));
 auto endResult=dev->EndScene();guard.scene=false;if(FAILED(endResult))return endResult;}
 }

 return S_OK;}();}catch(...){if(logger)logger(LDB_HOST_LOG_ERROR,"Lyric render failed");result=E_FAIL;}
 return FAILED(restoration)?E_UNEXPECTED:result;
}
bool load(const std::filesystem::path& pluginDirectory){try{directory=pluginDirectory/L"L4D2DangoMusic";auto path=directory/L"config.json";
 std::error_code fontDirectoryError;std::filesystem::create_directories(directory/L"fonts",fontDirectoryError);
 if(std::filesystem::exists(path)){std::ifstream f(path);cfg=decodeConfig(nlohmann::json::parse(f));}
 std::atomic_store(&settings,std::make_shared<const Config>(cfg));std::atomic_store(&savedSettings,std::filesystem::exists(path)?std::make_shared<const Config>(cfg):std::shared_ptr<const Config>{});source_walls::configure(cfg);nativeHud.loadAppearance(cfg.hud);externalCameraTest.store(cfg.cinematicEnabled);

 note("L4D2DangoMusic 1.2.3-rc1 config="+path.u8string()+" mode="+(cfg.demo?"DEMO":"BLF/LX")+" port="+std::to_string(cfg.port)+" offsetMs="+std::to_string(cfg.offset)+" displayMode="+cfg.mode);
 note("Steam sync fix1: in-game SteamClient user/pipe lifecycle probes disabled");
 if(stopping.load())return FALSE;worker=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,&musicWorkerMain,nullptr,0,nullptr));if(!worker){note("Music worker start failed");return FALSE;}return TRUE;}catch(const std::exception& e){if(logger)logger(LDB_HOST_LOG_ERROR,e.what());return FALSE;}catch(...){return FALSE;}}
void WINAPI created(IDirect3DDevice9*){worldFollowReset();world_follow::installed=nullptr;world_follow::diagnosticInstalled=nullptr;renderResources.release();nativeHud.release();wallTextState.reset();++deviceGeneration;anchors.reset();worldPeakEntries.clear();peakIndex=-1;worldLyricLifecycle.reset();clear();reportedErrors=0;drewPixels=false;note("L4D2DangoMusic device lifecycle: created/destroyed; textures cleared");}
void WINAPI beforeReset(IDirect3DDevice9*,const D3DPRESENT_PARAMETERS*,BOOL){worldFollowReset();renderResources.release();nativeHud.beforeReset();wallTextState.reset();anchors.reset();worldPeakEntries.clear();peakIndex=-1;worldLyricLifecycle.reset();clear();}
void WINAPI afterReset(IDirect3DDevice9*,HRESULT hr,BOOL){nativeHud.afterReset(hr);++deviceGeneration;reportedErrors=0;checked(hr,5,"Reset");note("L4D2DangoMusic Reset completed; textures will rebuild");}
void WINAPI shutdown(){worldFollowReset();renderResources.release();nativeHud.shutdown();source_camera::frameListener=nullptr;source_walls::stop();source_entities::enabled=false;source_entities::browseRequested=false;source_entities::autoRequested=false;std::atomic_store(&source_entities::automaticRequest,std::make_shared<const inventory::FollowRequest>());std::atomic_store(&source_entities::followRequest,std::make_shared<const inventory::FollowRequest>());clear();}
}
namespace {
// Skip only after full preparation has observed the inactive edge and
// released its resources. Settings/preview/notice/playback changes wake it.
thread_local bool renderIdle=false;
bool canSkipIdleRender(){
 if(!renderIdle||worldFollowPreview.load()||fontReloadRequested.load())return false;
 runtime_demand::IdleInput i;i.previouslyIdle=true;
 i.resetPending=displayResetRequested.load()||resetDisplayRevision.load();
 i.preview=positionPreview.load()||wallPositionPreview.load()||followPositionPreview.load();i.menu=nativeHud.isOpen();
 if(i.resetPending||i.preview||i.menu)return false;
 const auto c=std::atomic_load(&settings);i.settingsChanged=c!=renderedSettings;
 if(i.settingsChanged)return false;
 const auto follow=std::atomic_load(&followSettings);i.followChanged=c->enabled&&follow->revision!=lastFollowRevision;
 const auto notice=std::atomic_load(&menuNotice);const auto tick=now();
 i.notice=!notice->text.empty()&&uint64_t(tick)>=notice->tick&&uint64_t(tick)-notice->tick<2000;
 i.enabled=c->enabled;i.demo=c->demo;i.sample=follow->sample;
 i.fixedWall=source_walls::enabled.load()&&!c->wallLiveLyrics;
 i.diagnostic=build::diagnostics&&(c->cameraDiagnostics||c->debugOverlay||c->worldTestAnchor||c->wallDebug);
 if(i.enabled)i.metadata=playbackAvailability(*std::atomic_load(&snapshot),tick).metadata;
 return runtime_demand::skipPresent(i);
}
l4npresent::Endpoint presentEndpoint;
thread_local std::optional<RenderPlan> preparedPlan;
thread_local IDirect3DDevice9* worldFrameDevice=nullptr;
BOOL WINAPI presentEnter(void*) noexcept {
 if(lifetime::closing.load())return FALSE;
 lifetime::callbacks.fetch_add(1);
 if(lifetime::closing.load()){lifetime::callbacks.fetch_sub(1);return FALSE;}return TRUE;
}
void WINAPI presentLeave(void*) noexcept {lifetime::callbacks.fetch_sub(1);}
HRESULT WINAPI presentPrepare(void*,const l4npresent::Frame* frame){
 // Demand-gated: F7 stage only observes the scene when world-follow is used.
 const auto worldSettings=std::atomic_load(&settings);
 const bool worldWanted=worldSettings->worldFollowOcclusion&&((worldSettings->enabled&&worldSettings->worldFollow)||worldFollowPreview.load());
 source_scene::wanted.store(worldWanted,std::memory_order_release);
 source_scene::bindDevice(worldWanted?frame->device:nullptr);
 world_follow::disarm();
 depth_calibration::begin(false);
 followWorld.clearPlan();worldFrameDevice=frame->device;
 if(worldFollowLogActive){
  // The old projection-calibration path is relevant only when F7 cannot hook.
  if(!source_scene::installed.load(std::memory_order_acquire)){
   const bool calibrated=depth_calibration::profile.ready(GetTickCount64());
   if(calibrated!=worldFollowCalibrated){
    if(logger)logger(calibrated?plugin_log::Info:plugin_log::Warning,calibrated?(worldFollowEverCalibrated?"WorldFollow scene projection recalibrated":"WorldFollow scene projection calibrated"):"WorldFollow scene projection invalidated");
    worldFollowCalibrated=calibrated;if(calibrated)worldFollowEverCalibrated=true;
   }
  }
  if(plugin_log::debugEnabled()){
   static uint64_t last=0;auto tick=GetTickCount64();
   if(!last||tick-last>=30000){last=tick;worldFollowSummary(plugin_log::Debug,"periodic");}
  }
 }
 if(world_follow::fault.load()){static bool reported=false;if(!reported){reported=true;if(logger)logger(plugin_log::Error,"WorldFollow state restore failed; early backend disabled until restart");}}
 nativeHud.pollHotkey(frame->device);
 if(canSkipIdleRender())return S_FALSE;
 preparedPlan.emplace();PresentInfo info{frame->path==l4npresent::ChainPresent,frame->chain};
 if(!prepareRender(frame->device,&info,*preparedPlan)){renderResources.release();renderIdle=true;return S_FALSE;}
 renderIdle=false;return S_OK;
}
HRESULT WINAPI presentDraw(void*,const l4npresent::Draw* draw){
 if(!preparedPlan)return E_FAIL;
 auto hr=render(draw->frame.device,*preparedPlan,draw->back,draw->desc);
 if(hr==S_OK)++presentationCount;else if(FAILED(hr))++restoreErrors;return hr;
}
void WINAPI presentFinish(void*,std::uint32_t outcome) noexcept {
 preparedPlan.reset();if(outcome==l4npresent::RestoreFailed)++restoreErrors;
 try{
  followEarlyArmed=outcome==l4npresent::Drawn&&followWorld.ready&&!followWorld.quads.empty()&&!lifetime::closing.load()&&followRecovery.arm(uint64_t(now()),cfg.worldFollowOcclusion,true,world_follow::fault.load());
  followPairBefore=source_scene::surfaceCaptures.load();followMissBefore=source_scene::surfaceProbeMisses.load();followStageBefore=source_scene::stageConsumerCalls.load();
  if(followEarlyArmed){
   if(source_scene::installed.load(std::memory_order_acquire)){
    worldFollowSessionF7=true;
    // F7 is the sole world-lyric stage whenever the verified hook is installed.
    // Screen fallback still follows the existing handled/missing timer.
    // Reset after Present has consumed the previous frame's draw status.
    world_follow::disarm();
    world_follow::attempted=world_follow::handled=false;
    if(!worldFollowLogActive){worldFollowLogActive=true;note("WorldFollow main-scene rendering active");}
   }else if(world_follow::arm(worldFrameDevice,&drawFollowWorld,cfg.worldFollowOcclusion,false)){
    worldFollowSessionF7=false;
    if(!worldFollowLogActive){worldFollowLogActive=true;note("WorldFollow compatibility renderer active (main-scene stage unavailable)");}
   }else{
    static bool reported=false;
    if(!reported){reported=true;if(logger)logger(plugin_log::Warning,"WorldFollow backend unavailable; screen fallback remains configured");}
    world_follow::release();worldFollowLogStop();
   }
  }else{world_follow::release();worldFollowLogStop();}
 }catch(...){followEarlyArmed=false;world_follow::release();worldFollowLogStop();}worldFrameDevice=nullptr;
}
HRESULT WINAPI presentCreated(void*,IDirect3DDevice9* d){cfg=*std::atomic_load(&settings);created(d);renderIdle=false;return S_OK;}
HRESULT WINAPI presentBeforeReset(void*,IDirect3DDevice9* d,const D3DPRESENT_PARAMETERS* p,BOOL ex){source_scene::wanted=false;source_scene::bindDevice(nullptr);beforeReset(d,p,ex);return S_OK;}
HRESULT WINAPI presentAfterReset(void*,IDirect3DDevice9* d,HRESULT hr,BOOL ex){afterReset(d,hr,ex);renderIdle=false;return S_OK;}
bool disconnectPresent(){
 const auto deadline=GetTickCount64()+1000;
 do{auto hr=presentEndpoint.disconnect();if(SUCCEEDED(hr))return true;if(hr!=E_PENDING||l4npresent::dispatchDepth)return false;Sleep(1);}while(GetTickCount64()<deadline);
 return false;
}
std::filesystem::path pluginDirectory;
void fileLog(int level,const char* message){static plugin_log::Sink sink;sink.write(pluginDirectory/L"L4D2DangoMusic",level,message);}
std::string menuText;
const char* menuAction(void*);
std::string escaped(std::string s){std::string out;for(char c:s){if(c=='"'||c=='\\')out+='\\';if(c!='\r'&&c!='\n')out+=c;}return out;}
std::string item(const std::string& label,uintptr_t id,bool reserved=false){if(label.rfind(u8"返回",0)==0&&id!=847)return {};char callback[32],data[32];std::snprintf(callback,sizeof(callback),"0x%lx",static_cast<unsigned long>(reinterpret_cast<uintptr_t>(&menuAction)));std::snprintf(data,sizeof(data),"0x%lx",static_cast<unsigned long>(id));return "\""+escaped(label)+"\" { \"callback\" \""+callback+"\" \"user_data\" \""+data+"\""+(reserved?" \"reserved\" \"1\"":"")+" }\n";}
const char* page(const std::string& title,const std::string& rows,unsigned pinned=0){menuText="\""+escaped(title)+"\" {\n"+(pinned?"\"pinned_rows\" \""+std::to_string(pinned)+"\"\n":std::string{})+rows+"}\n";return menuText.c_str();}
const char* menuPage(const hud::Document& doc){std::string rows;if(!doc.note.empty())rows="\"description\" \""+escaped(doc.note)+"\"\n";if(!doc.sections.empty()){std::string starts;for(auto n:doc.sections){if(!starts.empty())starts+=",";starts+=std::to_string(n);}rows+="\"page_starts\" \""+starts+"\"\n";}for(auto& row:doc.rows)rows+=item(row.label,row.action,row.reserved);return page(doc.title,rows,unsigned(doc.pinned));}
#if DANGO_DIAGNOSTICS
std::vector<std::string> relatedModules(){std::vector<std::string> paths;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,GetCurrentProcessId());if(snapshot==INVALID_HANDLE_VALUE)return paths;MODULEENTRY32W entry{};entry.dwSize=sizeof(entry);
 if(Module32FirstW(snapshot,&entry))do{if(entry.hModule==ownModule)continue;std::wstring name=entry.szModule;std::transform(name.begin(),name.end(),name.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?c+32:c;});
 if(name.find(L"dango")!=std::wstring::npos||GetProcAddress(entry.hModule,"L4D2DangoMusicShutdown")||GetProcAddress(entry.hModule,"LDBDangoMusicShutdown"))paths.push_back(std::filesystem::path(entry.szExePath).u8string());}while(Module32NextW(snapshot,&entry));CloseHandle(snapshot);return paths;}
const char* diagnosticMenu(bool audit=true){std::string rows=item(u8"版本：1.2.3-rc1；进程："+std::to_string(GetCurrentProcessId()),0)+item(u8"当前 DLL："+ownPath.u8string(),0);auto others=relatedModules();
 if(audit)note("Runtime audit pid="+std::to_string(GetCurrentProcessId())+" dll="+ownPath.u8string()+" related_modules="+std::to_string(others.size()));
 for(auto& path:others){rows+=item(u8"其他歌词模块："+path,0);if(audit)note("Other lyric module: "+path);}
 if(others.empty())rows+=item(u8"当前进程未发现其他相关模块（Host 需另查）",0);
 auto music=std::atomic_load(&snapshot);rows+=item(std::string(u8"播放器：")+(music->connected?(music->playing?u8"播放中":u8"暂停/停止"):u8"未连接")+u8"；会话 "+std::to_string(music->generation)+u8"；歌词 "+std::to_string(music->timeline.size()),0);
 return page(u8"L4D2DangoMusic 1.2.3-rc1 · 诊断",rows+item(u8"返回主菜单",0));}
#else
const char* diagnosticMenu(bool=true){return page(u8"版本与路径",item("L4D2DangoMusic 1.2.3-rc1",0)+item(ownPath.u8string(),0));}
#endif
void changeSettings(const Config& next,bool forceSourceRevision=false){auto published=next;if(!next.sync.enabled||!next.sync.discover)source_roster::enabled=false;auto previous=std::atomic_load(&settings);published.playbackSourceRevision=previous->playbackSourceRevision+((forceSourceRevision||previous->musicSource!=next.musicSource||previous->demo!=next.demo)?1:0);source_walls::configure(published);std::atomic_store(&settings,std::make_shared<const Config>(published));note("Settings applied enabled="+std::to_string(next.enabled)+" preset="+std::to_string(next.presetId)+" preview="+std::to_string(positionPreview.load()));}
std::string on(bool v){return v?u8"开":u8"关";}
const char* channelMenu(const Config& c,bool accent,unsigned channel){uint32_t color=accent?c.accent:c.textColor;unsigned value=(color>>((2-channel)*8))&255;std::string rows;
 const char* names[]={"R","G","B"};const char* labels[]={"-16","-1","+1","+16","0","64","128","192","255"};
 for(unsigned i=0;i<9;++i)rows+=item(labels[i],10000+(accent?1000:0)+channel*100+i);
 return page(std::string(accent?u8"光晕 ":u8"正文 ")+names[channel]+" = "+std::to_string(value)+" "+colorText(color),rows);}
std::string positionValue(float value,bool percent=false){char text[40];std::snprintf(text,sizeof(text),percent?"%.0f%%":"%.2f",percent?value*100:value);return text;}
const char* rootMenu(bool title);
const char* displayMenu(const Config& c){return menuPage(menus::display(c));}
const char* colorMenu(const Config& c){return menuPage(menus::colors(c));}
const char* animationMenu(const Config& c){return menuPage(menus::animation(c));}
const char* wallMenu(){auto c=*std::atomic_load(&settings);auto state=std::atomic_load(&source_walls::snapshot);return menuPage(menus::wall(c,state->message));}
const char* wallOptionsMenu(){auto c=*std::atomic_load(&settings);const char* sizes[]={u8"小80×28",u8"中120×40",u8"大180×60"};return page(u8"场景挂画参数",item(std::string(u8"新挂画尺寸：")+sizes[c.wallSize]+u8"（循环切换）",712)+item(u8"最多挂画："+std::to_string(c.wallCapacity)+u8"（2/4/6/8）",713)+item(u8"搜索距离："+std::to_string(int(c.wallRange))+u8"（300/600/900）",714)+item(u8"最小间距："+std::to_string(int(c.wallSpacing))+u8"（80/140/220）",715)+item(u8"旧句额外停留："+std::to_string(c.wallIndependentTiming?c.wallLingerMs:c.lingerMs)+u8"ms（点击使用独立设置）",716)+item(u8"淡出时间："+std::to_string(c.wallIndependentTiming?c.wallFadeMs:c.transition)+u8"ms（点击使用独立设置）",717)+item(menus::value(u8"挂画独立停留与退场",on(c.wallIndependentTiming)),727)+item(u8"返回场景挂画",30));}
std::string componentName(int index){return index==0?u8"歌名":index==1?u8"作者":u8"歌词 "+std::to_string(index-1);}
std::string previewExitRows(){return item(u8"动画预览："+on(positionPreviewMotion.load()),2006)+item(u8"保存设置并结束预览",2098)+item(u8"结束预览，暂不保存",2099);}
const char* positionHome(const Config& c){return page(u8"位置调节 · 固定预览",item(u8"歌词位置与数量（"+std::to_string(c.layout.lyricCount)+u8" 个位置）",2001)+item(u8"歌名：高度、远近与大小",2100)+item(u8"作者：高度、远近与大小",2101)+item(u8"全部组件位置重置",2004)+previewExitRows());}
const char* positionGroup(const Config& c,bool lyrics){std::string rows;
 if(lyrics){rows+=item(u8"全部歌词高度",3201)+item(u8"全部歌词远近",3202)+item(u8"歌词位置数量："+std::to_string(c.layout.lyricCount),2003);for(int i=0;i<c.layout.lyricCount;++i)rows+=item(componentName(i+2),2102+i);rows+=item(u8"全部歌词位置重置",2005);}
 else rows=item(u8"歌名",2100)+item(u8"作者",2101);
 return page(lyrics?u8"歌词 · 按编号依次轮换":u8"歌名与作者",rows+item(u8"返回位置调节",2000)+previewExitRows());}
const char* componentMenu(const Config& c,int index){auto p=component(c.layout,index);return page(componentName(index)+u8" · 固定预览",item(menus::value(u8"左右位置",positionValue(p.x,true)),3000+index*10)+item(menus::value(u8"高低位置",positionValue(p.y,true)),3001+index*10)+item(menus::value(u8"距离",positionValue(p.distance)),3002+index*10)+item(menus::value(u8"组件大小",positionValue(p.size)+"x"),3003+index*10)+item(u8"重置此位置",2300+index));}
const char* positionAxisMenu(const Config& c,int index,int axis){bool group=index==2+MaxLyricSlots;auto p=group?c.layout.lyrics[0]:component(c.layout,index);const char* names[]={u8"左右",u8"高度（距上边缘）",u8"距离",u8"大小"};
 const char* choices[][5]={{u8"向左 5%",u8"向左 1%",u8"向右 1%",u8"向右 5%",u8"恢复默认左右"},{u8"向上 5%",u8"向上 1%",u8"向下 1%",u8"向下 5%",u8"恢复默认高度"},{u8"拉近 50",u8"拉近 10",u8"推远 10",u8"推远 50",u8"恢复默认距离"},{"-0.25x","-0.05x","+0.05x","+0.25x",u8"恢复默认大小"}};
 std::string rows;for(int choice=0;choice<5;++choice)rows+=item(choices[axis][choice],20000+index*1000+axis*100+choice);
 std::string value=positionValue(positionAxis(p,axis),axis<2);if(group){float lo=positionAxis(p,axis),hi=lo;for(int i=1;i<c.layout.lyricCount;++i){auto other=c.layout.lyrics[i];lo=std::min(lo,positionAxis(other,axis));hi=std::max(hi,positionAxis(other,axis));}value=positionValue(lo,axis<2)+" ~ "+positionValue(hi,axis<2);}
 return page((group?std::string(u8"全部歌词"):componentName(index))+" · "+names[axis]+": ["+value+"]",rows);}
void setFollow(follow::Settings next){auto old=std::atomic_load(&followSettings);next.revision=old->revision+1;std::atomic_store(&followSettings,std::make_shared<const follow::Settings>(next));auto request=next.target;request.enabled=request.enabled&&next.enabled;std::atomic_store(&source_entities::followRequest,std::make_shared<const inventory::FollowRequest>(request));note("Entity follow enabled="+std::to_string(next.enabled)+" epoch="+std::to_string(next.target.epoch)+" handle="+std::to_string(next.target.handle)+" sample="+std::to_string(next.sample)+" offset="+std::to_string(next.offset.x)+","+std::to_string(next.offset.y)+","+std::to_string(next.offset.z)+" size="+std::to_string(next.size)+" bob="+std::to_string(next.bobEnabled)+" period="+std::to_string(next.bobPeriod)+" amplitude="+std::to_string(next.bobAmplitude));}
const char* followMenu(){auto state=std::atomic_load(&followSettings);auto frame=std::atomic_load(&source_entities::followSnapshot);auto camera=std::atomic_load(&source_camera::snapshot);auto result=follow::resolve(*frame,state->target,camera->epoch,uint64_t(now()));std::string status=!state->enabled?u8"跟随未开启":!state->target.enabled?u8"请先锁定目标":result.status;if(state->enabled&&!std::atomic_load(&settings)->enabled)status=u8"歌词总开关已关闭";else if(state->enabled&&!usableCamera(*camera,uint64_t(now())))status=u8"等待有效游戏相机";if(!followNotice.empty()&&uint64_t(now())<followNoticeUntil)status=followNotice;auto target=follow::find(*frame,follow::effectiveHandle(*frame,state->target));if(target)status=target->className+" #"+std::to_string(target->index)+" · "+status;
 return page(u8"手动锁定与解除",item(menus::value(u8"手动跟随",on(state->enabled)),820)+item(u8"锁定准星附近目标（并开启）",821)+item(u8"切换下一个视野内目标",822)+item(u8"解除当前锁定",824)+item(menus::value(u8"目标类型筛选",follow::filterName(state->filter)),811)+item(menus::value(u8"当前目标状态",status),0));}

const char* followLayoutMenu(){auto f=std::atomic_load(&followSettings);return page(u8"实体歌词布局 · 固定预览",item(menus::value(u8"左右偏移",positionValue(f->offset.y)),813)+item(menus::value(u8"高低偏移",positionValue(f->offset.z)),814)+item(menus::value(u8"前后偏移",positionValue(f->offset.x)),815)+item(menus::value(u8"组件大小",positionValue(f->size)+"x"),816)+item(u8"重置实体布局",817)+item(u8"先锁定目标；沿实体局部坐标，本次会话有效",0));}
const char* followLayoutAxisMenu(int axis){auto f=std::atomic_load(&followSettings);const char* names[]={u8"左右",u8"高度",u8"前后偏移",u8"大小"};const char* choices[][5]={{u8"向左 10",u8"向左 1",u8"向右 1",u8"向右 10",u8"恢复默认"},{u8"向上 10",u8"向上 1",u8"向下 1",u8"向下 10",u8"恢复默认"},{u8"向后 10",u8"向后 1",u8"向前 1",u8"向前 10",u8"恢复默认"},{"-0.25x","-0.05x","+0.05x","+0.25x",u8"恢复默认"}};std::string rows;for(int choice=0;choice<5;++choice)rows+=item(choices[axis][choice],8500+axis*10+choice);return page(menus::value(names[axis],positionValue(follow::layoutAxis(*f,axis))+(axis==3?"x":"")),rows);}
const char* followBobMenu(){auto f=std::atomic_load(&followSettings);return page(u8"实体歌词 · 整句上下往复",item(menus::value(u8"运动开关",on(f->bobEnabled)),8600)+item(menus::value(u8"完整周期",positionValue(f->bobPeriod)+u8" 秒"),0)+item(u8"周期 -0.1 秒",8601)+item(u8"周期 +0.1 秒",8602)+item(menus::value(u8"上下各移动",positionValue(f->bobAmplitude)+u8" 游戏单位"),0)+item(u8"幅度 -0.1",8603)+item(u8"幅度 +0.1",8604)+item(u8"恢复默认（关闭，0.5秒，幅度1）",8605));}
const char* movementMenu(const Config& c){return page(u8"歌词移动与实体平滑",item(menus::value(u8"全局换句位置移动",on(c.lyricMove)),110011)+item(menus::value(u8"实体移动平滑",on(c.entitySmooth)),110010)+item(menus::value(u8"移动曲线",movement::name(c.moveCurve)),879)+item(menus::value(u8"移动耗时",std::to_string(c.moveMs)+"ms"),0)+item(u8"耗时 -0.1秒",110013)+item(u8"耗时 +0.1秒",110014));}
std::string aimedAutoKey(){auto f=std::atomic_load(&source_entities::snapshot);auto camera=std::atomic_load(&source_camera::snapshot);CameraPose eye;if(!usableCamera(*camera,uint64_t(now()))||!cameraPose(*camera,eye))return {};auto r=autofollow::aimed(*f,*camera,eye,uint64_t(now()));return r?autofollow::semanticKey(*r):std::string{};}
std::string autoGroupState(const Config& c,int group=-1){auto state=autofollow::counts(autoTypes,c.autoFollow,group);return state.first==0?(group<0&&!c.autoFollow.rules.empty()?u8"部分开启":u8"关闭"):state.first==state.second?u8"开启":u8"部分开启";}
const char* visualMenu(const Config& c){return page(u8"彩色、混色与渐变",item(menus::value(u8"着色方式",chroma::name(c.colorEffect)),891)+item(u8"新增视觉配色预设",892)+item(menus::value(u8"混色强度",positionValue(c.colorAmount)),0)+item(u8"强度 -0.1",120010)+item(u8"强度 +0.1",120011)+item(menus::value(u8"流动速度",positionValue(c.colorSpeed)),0)+item(u8"速度 -0.1",120012)+item(u8"速度 +0.1",120013)+item(u8"示例预览（第二色使用光晕颜色）",27));}
const char* automaticMenu(const Config& c){autofollow::discover(autoTypes,*std::atomic_load(&source_entities::snapshot),c.autoFollow);return page(u8"自动追踪 · 保存后跨游戏保留",item(menus::value(u8"自动追踪",on(c.autoFollow.enabled)),110000)+item(menus::value(u8"全部类型一键开关",autoGroupState(c)),110001)+item(u8"特感与 Boss",871)+item(u8"队友与角色",872)+item(u8"武器与物品",873)+item(u8"其他实体",874)+item(u8"瞄准识别并设置此类型",875)+item(menus::value(u8"搜索范围",positionValue(c.autoFollow.range)),5430));}
const char* automaticAimMenu(const Config& c){auto key=aimedAutoKey();std::string label=key.empty()?u8"尚未识别，请对准目标稍等":key;for(const auto& type:autoTypes)if(type.key==key){label=type.label;break;}hud::Document doc{u8"准星类型 · "+label,{{u8"开启此类型（并开启自动追踪）",key.empty()?0u:110005u,true},{u8"关闭此类型",key.empty()?0u:110006u,true},{u8"搜索范围 -100",110003},{u8"搜索范围 +100",110004}}};doc.note=menus::value(u8"已选规则",on(!key.empty()&&autoRule(c.autoFollow,key)))+u8" · 搜索范围 "+positionValue(c.autoFollow.range);return menuPage(doc);}
const char* automaticCategoryMenu(const Config& c,int group){auto f=std::atomic_load(&source_entities::snapshot);autofollow::discover(autoTypes,*f,c.autoFollow);const char* names[]={u8"特殊感染者",u8"队友与角色",u8"武器与物品",u8"其他实体"};std::string rows=item(menus::value(u8"一键开关",autoGroupState(c,group)),autofollow::counts(autoTypes,c.autoFollow,group).second?110030+group:0,true);for(size_t i=0;i<autoTypes.size();++i)if(autoTypes[i].group==group)rows+=item(menus::value(autoTypes[i].label,on(autoRule(c.autoFollow,autoTypes[i].key))),100000+i);return page(names[group],rows,1);}
void followAction(uintptr_t id){auto next=*std::atomic_load(&followSettings);followNotice.clear();followNoticeUntil=uint64_t(now())+2000;
 if(id==820)next.enabled=!next.enabled;
 else if(id==823)next.sample=!next.sample;
 else if(id==824||id==847){next.target={};next.enabled=false;followNotice=u8"已关闭实体跟随，恢复普通歌词";}
 else if(id>=825&&id<825+follow::FilterCount){next.filter=follow::Filter(id-825);next.target={};next.enabled=false;}
 else if(id>=840&&id<=846){if(id==846)next.offset={0,0,32};else{auto axis=(id-840)/2;float* v=axis==0?&next.offset.x:axis==1?&next.offset.y:&next.offset.z;*v=std::clamp(*v+(id%2?10.f:-10.f),-512.f,512.f);}}
 else if(id==821||id==822){auto frame=std::atomic_load(&source_entities::snapshot);auto camera=std::atomic_load(&source_camera::snapshot);CameraPose eye;
 if(!usableCamera(*camera,uint64_t(now()))||!cameraPose(*camera,eye)){followNotice=u8"等待有效游戏相机";return;}
 auto targets=follow::candidates(*frame,*camera,eye,next.filter,uint64_t(now()));
 if(targets.empty()||(id==821&&targets.front().score>60.5f)){followNotice=u8"未找到合适目标，请对准物体并稍等";return;}
 auto chosen=targets.begin();if(id==822){auto previous=std::find_if(targets.begin(),targets.end(),[&](const auto& t){return t.handle==next.target.handle;});if(previous!=targets.end()&&++previous!=targets.end())chosen=previous;}
 next.target={true,frame->epoch,chosen->handle};next.enabled=true;followNotice=u8"已锁定 "+chosen->name;
 }
 setFollow(next);}
std::string wallPreviewRows(){return item(u8"保存设置并结束预览",2098)+item(u8"结束预览，暂不保存",2099);}
const char* wallLayoutMenu(){return page(u8"挂画文字布局 · 固定预览",item(u8"歌名",721)+item(u8"作者",722)+item(u8"歌词（原文与翻译）",723)+item(u8"重置全部挂画文字位置",724)+wallPreviewRows());}
const char* wallComponentMenu(const Config& c,int i){auto p=wallComponent(c.wallLayout,i);return page((i==0?std::string(u8"歌名"):i==1?std::string(u8"作者"):std::string(u8"歌词（原文与翻译）"))+u8" · 挂画位置",item(menus::value(u8"左右",positionValue(p.x,true)),730+i*4)+item(menus::value(u8"高度（距上边缘）",positionValue(p.y,true)),731+i*4)+item(menus::value(u8"大小",positionValue(p.size)+"x"),732+i*4)+item(menus::value(u8"离表面距离",positionValue(p.depth)),733+i*4)+item(u8"重置此组件",750+i)+wallPreviewRows());}
const char* wallAxisMenu(const Config& c,int i,int axis){auto p=wallComponent(c.wallLayout,i);const char* names[]={u8"左右",u8"高度",u8"大小",u8"离表面距离"};const char* choices[][5]={{u8"向左 5%",u8"向左 1%",u8"向右 1%",u8"向右 5%",u8"恢复默认"},{u8"向上 5%",u8"向上 1%",u8"向下 1%",u8"向下 5%",u8"恢复默认"},{"-0.25x","-0.05x","+0.05x","+0.25x",u8"恢复默认"},{"-0.5","-0.05","+0.05","+0.5",u8"恢复默认"}};std::string rows;for(int n=0;n<5;++n)rows+=item(choices[axis][n],40000+i*1000+axis*100+n);return page(std::string(names[axis])+" · "+positionValue(wallAxis(p,axis),axis<2),rows+wallPreviewRows());}
catalog::State menuCatalogState(const Config& c){catalog::State state;state.scope=presetScope;state.worldFollowStatus=worldFollowStatus(c);auto music=std::atomic_load(&snapshot);auto sync=std::atomic_load(&syncStatus);auto wall=std::atomic_load(&source_walls::snapshot);state.song=music->title;state.artist=music->artist;state.source=sync->activeSource;state.status=music->message;state.sourceLX=sync->lxActive&&sync->sourceRevision==c.playbackSourceRevision&&!c.demo&&c.musicSource<=1;state.wallStatus=wall->message;state.manualEnabled=std::atomic_load(&followSettings)->enabled;
 auto position=music->at(now());auto at=position<0?-1:indexAt(music->timeline,lyricPosition(position,c.demo?0:c.offset));if(at>=0&&size_t(at)<music->timeline.size()){const auto& line=music->timeline[size_t(at)];auto next=size_t(at+1)<music->timeline.size()?music->timeline[size_t(at+1)].start:line.start+5000;state.wordTiming=peak::Animation(line,next).hasWordTiming;}return state;}
void selectPreviewPage(uintptr_t id){fontPreview=fontmenu::page(id);worldFollowPreview=id>=5250&&id<=5254;bool effect=id==5060||id==27;positionPreview=effect||navigation::ordinaryPreview(id);positionPreviewMotion=effect;wallPositionPreview=navigation::wallPreview(id);followPositionPreview=navigation::followPreview(id);}
void restoreAllState(const Config& current){
 stopExternalCameraTest();
 auto next=reset::all(current);auto revision=current.playbackSourceRevision+1;resetDisplayRevision=revision;syncResetRequested=true;source_roster::enabled=false;syncRequests.drain();
 worldFollowPreview=false;positionPreview=false;positionPreviewMotion=false;wallPositionPreview=false;followPositionPreview=false;
 source_entities::browseRequested=false;source_entities::autoRequested=false;source_entities::enabled=false;source_entities::dumpRequested=false;source_entities::resetRequested=true;
 std::atomic_store(&source_entities::automaticRequest,std::make_shared<const inventory::FollowRequest>());setFollow(follow::Settings{});source_walls::clearRequested=true;source_walls::placeAt=0;source_walls::submit(wallscene::Ticket{});
 changeSettings(next,true);nativeHud.loadAppearance(next.hud);displayResetRequested=true;presetScope=0;nativeHud.requestRoot();wake.notify_all();}
std::vector<fontcatalog::Choice> systemFontChoices,privateFontChoices;
bool systemFontsScanned=false,privateFontsScanned=false;
const char* menuActionImpl(void* argument){uintptr_t id=reinterpret_cast<uintptr_t>(argument);std::lock_guard<std::mutex> lock(settingsMutex);auto c=*std::atomic_load(&settings);wallPositionPreview=false;
 if(id==5070){
  const auto resolved=std::atomic_load(&fontResolution);
  const bool pending=resolved->requested!=c.lyricFont||(!resolved->fallback&&resolved->actual.empty());
  std::string status=(pending||fontReloadRequested.load())?u8"等待字体加载":(resolved->fallback?(resolved->actual.empty()?u8"加载失败 · 无可用字体":u8"加载失败 · 已回退 "):u8"实际字体 · ")+resolved->actual;
  hud::Document doc{u8"歌词字体 · 全局",{
   {menus::value(u8"当前字体",c.lyricFont.face),0},
   {u8"选择系统字体",5071},{u8"选择自定义字体文件",5072},
   {menus::value(u8"字重",std::to_string(c.lyricFont.weight)),71000},
   {menus::value(u8"斜体",on(c.lyricFont.italic)),71001},
   {u8"字距 -1 · "+std::to_string(c.lyricFont.spacing),71002},
   {u8"字距 +1",71003},{u8"刷新字体列表",71004},{u8"恢复默认字体",71005}}};
  doc.note=status+u8"；原文、翻译、歌名、作者共用；返回主菜单保存。";return menuPage(doc);
 }
 if(id==5071){
  hud::Document doc{u8"系统字体 · 分类选择",{{u8"常用字体",5073},{u8"A - F",5074},{u8"G - L",5075},{u8"M - R",5076},{u8"S - Z",5077},{u8"其他语言及符号",5078},{u8"全部字体",5079}}};
  doc.note=u8"选择分类后浏览；[- / =] 翻页。";return menuPage(doc);
 }
 if(id==5072||fontmenu::groupPage(id)){
  auto& choices=id==5072?privateFontChoices:systemFontChoices;
  auto& scanned=id==5072?privateFontsScanned:systemFontsScanned;
  if(!scanned){try{choices=id==5072?fontcatalog::privateFonts(directory/L"fonts"):fontcatalog::systemFonts();}catch(const std::exception&){choices.clear();}scanned=true;}
  hud::Document doc{id==5072?u8"自定义字体":u8"系统字体",{}};
  uintptr_t base=id==5072?73000:72000;size_t count=0;
  for(size_t i=0;i<choices.size();++i){
   const auto& choice=choices[i];if(id!=5072&&!fontmenu::matches(id,choice.face))continue;
   std::string label=(c.lyricFont.face==choice.face&&c.lyricFont.file==choice.file?"[*] ":"")+choice.face;
   if(!choice.file.empty())label+=" / "+choice.file;
   doc.rows.push_back({fontmenu::shortLabel(label),base+i});++count;
  }
  doc.note=u8"当前： "+fontmenu::shortLabel(c.lyricFont.face)+u8" · "+std::to_string(count)+u8" 项；选择即预览";
  if(id==5072)doc.note+=u8"；可信字体放入 fonts 目录";
  const auto resolved=std::atomic_load(&fontResolution);if(resolved->requested==c.lyricFont&&resolved->fallback)doc.note+=u8"；加载失败，已回退";
  if(doc.rows.empty())doc.rows.push_back({u8"未发现可用字体",0});
  return menuPage(doc);
 }
 if((id>=72000&&id<72512)||(id>=73000&&id<73512)){
  const auto& choices=id<73000?systemFontChoices:privateFontChoices;size_t index=size_t(id-(id<73000?72000:73000));
  if(index<choices.size()){auto previous=c.lyricFont;c.lyricFont.face=choices[index].face;c.lyricFont.file=choices[index].file;if(previous!=c.lyricFont)changeSettings(c);else {auto resolved=std::atomic_load(&fontResolution);if(resolved->fallback)fontReloadRequested=true;}}
  return nullptr;
 }
 if(id>=71000&&id<=71005){
  switch(id){case 71000:c.lyricFont.weight=c.lyricFont.weight>=900?100:std::min(900,c.lyricFont.weight+100);break;
  case 71001:c.lyricFont.italic=!c.lyricFont.italic;break;
  case 71002:c.lyricFont.spacing=std::max(-8,c.lyricFont.spacing-1);break;
  case 71003:c.lyricFont.spacing=std::min(24,c.lyricFont.spacing+1);break;
  case 71004:systemFontsScanned=privateFontsScanned=false;systemFontChoices.clear();privateFontChoices.clear();if(!c.lyricFont.file.empty()||std::atomic_load(&fontResolution)->fallback)fontReloadRequested=true;return nullptr;
  case 71005:c.lyricFont={};break;}
  if(c.lyricFont!=std::atomic_load(&settings)->lyricFont)changeSettings(c);return nullptr;
 }
 if(id==9751){
  c.cinematicEnabled=!c.cinematicEnabled;changeSettings(c);
  if(c.cinematicEnabled)startExternalCameraTest();else stopExternalCameraTest();
  return nullptr;
 }
 if(id>=9761&&id<=9767){
  if(id<=9765)c.cinematicMixedMask^=int(cinematic::styleBit(cinematic::Style(id-9760)));
  else c.cinematicMixedMask=id==9766?int(cinematic::allStyles):0;
  changeSettings(c);return nullptr;
 }
 if(id==9757){
  std::string rows;
  for(int i=1;i<=5;++i)rows+=item(std::string(cinematic::styleName(i))+(cinematic::allowedStyle(cinematic::Style(i),unsigned(c.cinematicMixedMask))?u8" [开]":u8" [关]"),9760+i);
  rows+=item(u8"全部勾选",9766)+item(u8"全部取消",9767);
  if(!c.cinematicMixedMask)rows+=item(u8"未选择镜头 · 混合运镜暂停",0);
  return page(u8"混合运镜设置",rows);
 }
 if(id==9752){c.cinematicLyrics=!c.cinematicLyrics;changeSettings(c);return nullptr;}
 if(id==9753){c.cinematicStyle=(c.cinematicStyle+1)%6;changeSettings(c);return nullptr;}
 if(id==9756){c.cinematicKeepFreeCamera=!c.cinematicKeepFreeCamera;changeSettings(c);return nullptr;}
 if(id==9754||id==9755){c.cinematicIdleSeconds=std::clamp(c.cinematicIdleSeconds+(id==9754?-1:1),1,120);changeSettings(c);return nullptr;}
 if(id==9750){
  L4D2VisualCameraStatusV1 s{};
  const bool found=visualcamera::status(s);
  const char* owner=found?(s.owner==L4D2VISUAL_CAMERA_OWNER_EXTERNAL?"DangoMusic":s.owner==L4D2VISUAL_CAMERA_OWNER_USER?"User FreeCamera":"Native"):"Unavailable";
  std::string rows;
  rows+=item(externalCameraTest.load()?u8"关闭 AFK 运镜":u8"启用 AFK 运镜",9751);
  rows+=item(c.cinematicLyrics?u8"运镜与歌词联动：[开]":u8"运镜与歌词联动：[关]",9752);
  rows+=item(std::string(u8"运镜风格：")+cinematic::styleName(c.cinematicStyle),9753);
  rows+=item(u8"混合运镜设置",9757);
  rows+=item(u8"首次闲置等待 -1s · "+std::to_string(c.cinematicIdleSeconds)+"s",9754);
  rows+=item(u8"首次闲置等待 +1s",9755);
  rows+=item(c.cinematicKeepFreeCamera?u8"接管后视角：FreeCamera":u8"接管后视角：第一人称（默认）",9756);
  rows+=item(c.cinematicEnabled&&c.cinematicStyle==0&&!c.cinematicMixedMask?u8"混合运镜暂停 · 未选择镜头":externalCameraActive.load()?u8"运镜中":externalCameraTest.load()?u8"已启用 · 等待闲置":u8"已关闭",0);
  if(found&&s.external_requested&&s.owner==L4D2VISUAL_CAMERA_OWNER_NATIVE)rows+=item(u8"剩余等待："+std::to_string((s.idle_remaining_ms+999)/1000)+"s",0);
  rows+=item(std::string(u8"Visual ABI：")+(found?u8"已连接":u8"未找到或版本不匹配"),0);
  rows+=item(std::string(u8"接口授权：")+(found?(s.external_allowed?u8"允许":u8"关闭"):u8"不可用"),0);
  rows+=item(std::string(u8"当前控制权：")+owner,0);
  rows+=item(std::string(u8"用户放开键鼠交还：")+(found?std::to_string(s.idle_seconds)+"s":u8"未知"),0);
  rows+=item(u8"键鼠接管，闲置恢复；FreeCamera 快捷键退出后重新等待",0);
  rows+=item(u8"先在 Visual 的 FreeCamera 菜单授权外部接口",0);
  return page(u8"AFK 自动运镜",rows);
 }

 if(id==6000){presetScope=(presetScope+1)%4;return nullptr;}
 if(id>=6100&&id<6117){c=visual::apply(c,catalog::theme(unsigned(id-6100)),visual::Scope(presetScope));changeSettings(c);return nullptr;}
 if(id>=6200&&id<6208){int slot=int(id-6200);if(visual::occupied(c,slot)){try{c=visual::apply(c,c.visualPresets.at(slot),visual::Scope(presetScope));changeSettings(c);}catch(const std::exception& e){note(std::string("Saved preset rejected: ")+e.what());}}return nullptr;}
 if(id>=6600&&id<6600+catalog::FieldCount*5){if(catalog::adjust(c,id))changeSettings(c);return nullptr;}
 if(id==6500){c.outline=!c.outline;c.presetId=-1;changeSettings(c);return nullptr;}
 if(id==6900){auto next=reset::appearance(c);setFollow(reset::followAppearance(*std::atomic_load(&followSettings)));changeSettings(next);return nullptr;}
 if(id==6901){restoreAllState(c);return nullptr;}
 if(id==6902){nativeHud.requestBack();return nullptr;}
 if(id==6912){auto defaults=installedDefaults();c.layout.title=defaults.layout.title;c.layout.artist=defaults.layout.artist;changeSettings(c);return nullptr;}
 if(id==5410)return followMenu();if(id==5420)return automaticMenu(c);
 if(id==5430)return page(u8"自动追踪搜索范围 · "+positionValue(c.autoFollow.range),item(u8"范围 -100",110003)+item(u8"范围 +100",110004)+item(u8"恢复默认范围 1200",6501));
 if(id==6501){c.autoFollow.range=installedDefaults().autoFollow.range;changeSettings(c);return nullptr;}
 if(id==6904){followAction(847);c.autoFollow.enabled=false;changeSettings(c);return nullptr;}
 if(id==27){selectPreviewPage(27);return menuPage(*catalog::page(5060,c));}
 if(id>=5260&&id<=5279){unsigned axis=unsigned(id-5260)/5,choice=unsigned(id-5260)%5;float* values[]={&c.worldFollowHeight,&c.worldFollowX,&c.worldFollowSpacing,&c.worldFollowSize};const float defaults[]={-12,0,.37f,1},lo[]={-100,-120,.10f,.4f},hi[]={100,120,.75f,2},fine[]={2,2,.02f,.05f},coarse[]={10,10,.10f,.25f};auto& v=*values[axis];v=choice==4?defaults[axis]:std::clamp(v+(choice==0?-coarse[axis]:choice==1?-fine[axis]:choice==2?fine[axis]:coarse[axis]),lo[axis],hi[axis]);changeSettings(c);worldFollowPreview=true;return nullptr;}
 if(id==5280){c.worldFollowHeight=-12;c.worldFollowX=0;c.worldFollowSpacing=.37f;c.worldFollowSize=1;changeSettings(c);worldFollowPreview=true;return nullptr;}
 if(id>=5241&&id<=5246){switch(id){case 5241:c.worldFollow=!c.worldFollow;worldFollowPreview=false;break;case 5242:c.worldFollowLayout=(c.worldFollowLayout+1)%3;break;case 5243:c.worldFollowOcclusion=!c.worldFollowOcclusion;break;case 5244:c.worldFollowFallback=!c.worldFollowFallback;break;case 5245:c.worldFollowDistance=c.worldFollowDistance>=600?100:std::min(600.f,c.worldFollowDistance+50);break;case 5246:c.worldFollowMs=c.worldFollowMs>=1000?100:std::min(1000,c.worldFollowMs+100);break;}changeSettings(c);return nullptr;}
 if(id==5248){c.worldFollowNoDepthFallback=!c.worldFollowNoDepthFallback;changeSettings(c);return nullptr;}
 if(id==5247){c.worldFollowTilt=c.worldFollowTilt>=35?0:std::min(35.f,c.worldFollowTilt+5);changeSettings(c);return nullptr;}
 if(auto document=catalog::page(id,c,menuCatalogState(c))){selectPreviewPage(id);return menuPage(*document);}
 if(id==2003){selectPreviewPage(id);hud::Document doc{u8"歌词位置数量",{}};for(unsigned i=1;i<=MaxLyricSlots;++i)doc.rows.push_back({std::to_string(i)+u8" 个位置",2200+i});return menuPage(doc);}

 if(id==720||id==724){positionPreview=false;wallPositionPreview=true;if(id==724){c.wallLayout={};changeSettings(c);}return wallLayoutMenu();}
 if(id>=721&&id<=723){positionPreview=false;wallPositionPreview=true;return wallComponentMenu(c,int(id-721));}
 if(id>=730&&id<=741){positionPreview=false;wallPositionPreview=true;return wallAxisMenu(c,int(id-730)/4,int(id-730)%4);}
 if(id>=750&&id<=752){positionPreview=false;wallPositionPreview=true;int i=int(id-750);wallComponent(c.wallLayout,i)=wallComponent(WallTextLayout{},i);changeSettings(c);return wallComponentMenu(c,i);}
 if(id>=40000&&id<=42304){int code=int(id-40000),i=code/1000,axis=code%1000/100,choice=code%100;if(i>2||axis>3||choice>4)return nullptr;positionPreview=false;wallPositionPreview=true;adjustWallText(c.wallLayout,i,axis,choice);changeSettings(c);return wallAxisMenu(c,i,axis);}
 if(id==0||id==2099){positionPreview=false;return rootMenu(false);}
 if(id==2098){saveState=1;std::atomic_store(&pendingSave,std::make_shared<const Config>(c));positionPreview=false;return page(u8"保存设置 · 已恢复当前歌词",item(u8"已提交后台保存，返回查看结果",0));}
 if(id==1300){std::string rows;for(int i=0;i<7;++i)rows+=item(visual::presetName(i),1310+i);return page(u8"完整视觉预设 · 分项应用",rows+item(u8"我的预设（八个槽位）",1340)+item(u8"动画与样式预览",27));}
 if(id>=1310&&id<=1316){int index=int(id-1310);std::string rows;const char* scope[]={u8"整套外观",u8"只应用颜色与柔光",u8"只应用动画与退场",u8"只应用字号与排版"};for(int i=0;i<4;++i)rows+=item(scope[i],1500+index*10+i);return page(visual::presetName(index),rows+item(u8"预览当前效果",27));}
 if(id==1340){std::string rows;for(int i=0;i<8;++i)rows+=item(u8"槽位 "+std::to_string(i+1)+(visual::occupied(c,i)?u8" · 已记录":u8" · 空"),1350+i);return page(u8"我的外观收藏 · 保存设置后持久保留",rows);}
 if(id>=1350&&id<=1357){int slot=int(id-1350);std::string rows=item(u8"保存当前外观到此槽（覆盖）",1600+slot*10);if(visual::occupied(c,slot)){const char* scopes[]={u8"整套应用",u8"只应用颜色",u8"只应用动画",u8"只应用排版"};for(int i=0;i<4;++i)rows+=item(scopes[i],1601+slot*10+i);rows+=item(u8"清空此槽",1605+slot*10);}return page(u8"自定义槽位 "+std::to_string(slot+1),rows+item(u8"返回主菜单后请保存设置",0));}
 if(id==1370)return page(u8"原文与翻译独立样式",item(u8"原文大小、透明度与行宽",1373)+item(u8"翻译大小、间距与颜色",1374)+item(u8"逐字明暗与动态柔光",1380)+item(u8"七套预设与自定义收藏",1300)+item(u8"预览当前效果",27));
 if(id==1373)return page(u8"原文 · 大小 "+positionValue(c.visual.originalSize)+"x"+u8" · 透明度 "+positionValue(c.visual.originalOpacity)+u8" · 行宽 "+positionValue(c.lineWidthScale)+u8" · 歌名 "+positionValue(c.visual.metadataSize),item(u8"原文大小 -0.05",1780)+item(u8"原文大小 +0.05",1781)+item(u8"原文透明度 -0.1",1782)+item(u8"原文透明度 +0.1",1783)+item(u8"单行宽度 -0.1",1784)+item(u8"单行宽度 +0.1",1785)+item(u8"歌名作者缩放 -0.05",1786)+item(u8"歌名作者缩放 +0.05",1787)+item(u8"预览当前效果",27));
 if(id==1374)return page(u8"翻译 · 大小 "+positionValue(c.visual.translationSize)+u8" · 透明度 "+positionValue(c.visual.translationOpacity)+u8" · 间距 "+positionValue(c.visual.translationGap),item(u8"翻译大小 -0.05",1700)+item(u8"翻译大小 +0.05",1701)+item(u8"翻译透明度 -0.1",1702)+item(u8"翻译透明度 +0.1",1703)+item(u8"翻译间距 -2",1704)+item(u8"翻译间距 +2",1705)+item(u8"独立翻译颜色",1371)+item(menus::value(u8"翻译沿用原文配色",on(c.visual.translationFollow)),1706)+item(u8"原文和翻译预览",27));
 if(id==1371||id==1372){const char* names[]={u8"暖白",u8"纯白",u8"樱花粉",u8"冰蓝",u8"金色",u8"薄荷绿",u8"淡紫",u8"橘红"};std::string rows;for(int i=0;i<8;++i)rows+=item(names[i],(id==1371?1720:1730)+i);return page(id==1371?u8"翻译独立颜色":u8"当前词高光颜色",rows+item(u8"自定义 RGB",id==1371?1375:1379));}
 if(id==1375||id==1379){auto color=id==1375?c.visual.translationColor:c.visual.highlight;int base=id==1375?1376:1381;return page(std::string(id==1375?u8"翻译 RGB · ":u8"高光 RGB · ")+colorText(color),item("R: "+std::to_string((color>>16)&255),base)+item("G: "+std::to_string((color>>8)&255),base+1)+item("B: "+std::to_string(color&255),base+2));}
 if((id>=1376&&id<=1378)||(id>=1381&&id<=1383)){bool tr=id<=1378;int channel=int(id-(tr?1376:1381));const char* choices[]={"-16","-1","+1","+16","0","64","128","192","255"};std::string rows;for(int i=0;i<9;++i)rows+=item(choices[i],(tr?1800:1830)+channel*10+i);auto color=tr?c.visual.translationColor:c.visual.highlight;return page(std::string(tr?u8"翻译颜色 ":u8"高光颜色 ")+"RGB"[channel]+": "+std::to_string((color>>((2-channel)*8))&255),rows);}
 if(id>=1800&&id<=1858){int code=int(id-(id<1830?1800:1830)),channel=code/10,choice=code%10;if(channel>2||choice>8)return nullptr;auto& color=id<1830?c.visual.translationColor:c.visual.highlight;int shift=(2-channel)*8,value=(color>>shift)&255;int deltas[]={-16,-1,1,16},fixed[]={0,64,128,192,255};value=choice<4?std::clamp(value+deltas[choice],0,255):fixed[choice-4];color=(color&~(255u<<shift))|(uint32_t(value)<<shift);if(id<1830)c.visual.translationFollow=false;changeSettings(c);return nullptr;}
 if(id==1380)return page(u8"逐字分层 · 未唱 "+positionValue(c.visual.pending)+u8" · 已唱 "+positionValue(c.visual.sung),item(menus::value(u8"逐字明暗分层",on(c.visual.tone)),1750)+item(menus::value(u8"动态柔光",on(c.visual.dynamicGlow)),1751)+item(u8"未唱亮度 -0.1",1752)+item(u8"未唱亮度 +0.1",1753)+item(u8"已唱亮度 -0.1",1754)+item(u8"已唱亮度 +0.1",1755)+item(u8"当前词高光颜色",1372)+item(menus::value(u8"挂画柔光与描边",on(c.visual.wallEffects)),1756)+item(u8"逐字与翻译预览",27));
 if(id==1390){std::string rows;for(int i=0;i<5;++i)rows+=item(std::string(c.visual.exit==i?u8"当前 · ":"")+visual::exitName(i),1740+i);return page(u8"退场 · 平滑 "+std::to_string(c.visual.smoothMs)+"ms",rows+item(menus::value(u8"距离尺寸平滑",on(c.visual.smoothScale)),1760)+item(u8"平滑耗时 -50ms",1761)+item(u8"平滑耗时 +50ms",1762)+item(u8"预览退场与样式",27));}
 if(id==1395)return page(u8"整句悬浮 · 周期 "+positionValue(c.visual.bobPeriod)+u8"秒 · 幅度 "+positionValue(c.visual.bobAmount*1000)+u8"‰ · 弹跳 "+positionValue(c.visual.popStrength),item(menus::value(u8"整句缓慢悬浮",on(c.visual.bob)),1770)+item(u8"周期 -0.2秒",1771)+item(u8"周期 +0.2秒",1772)+item(u8"幅度 -1‰",1773)+item(u8"幅度 +1‰",1774)+item(u8"弹跳幅度 -0.1",1775)+item(u8"弹跳幅度 +0.1",1776)+item(menus::value(u8"柔和渐入",on(c.visual.softEntrance)),1777)+item(u8"预览当前效果",27));
 if(id>=1500&&id<=1563){int code=int(id-1500);if(code%10>3)return nullptr;try{c=visual::apply(c,visual::builtin(code/10),visual::Scope(code%10));changeSettings(c);}catch(const std::exception& e){note(std::string("Visual preset rejected: ")+e.what());}return nullptr;}
 if(id>=1600&&id<=1675){int code=int(id-1600),slot=code/10,action=code%10;try{if(action==0)visual::save(c,slot);else if(action>=1&&action<=4&&visual::occupied(c,slot))c=visual::apply(c,c.visualPresets.at(slot),visual::Scope(action-1));else if(action==5&&visual::occupied(c,slot))c.visualPresets[slot]=nullptr;else return nullptr;changeSettings(c);}catch(const std::exception& e){note(std::string("Saved visual preset rejected: ")+e.what());}return nullptr;}
 if(id>=1700&&id<=1787){auto adjust=[](float value,float delta,float low,float high){return std::clamp(std::round((value+delta)*1000)/1000,low,high);};
 if(id==1700||id==1701)c.visual.translationSize=adjust(c.visual.translationSize,id==1700?-.05f:.05f,.35f,1.5f);
 else if(id==1702||id==1703)c.visual.translationOpacity=adjust(c.visual.translationOpacity,id==1702?-.1f:.1f,.1f,1);
 else if(id==1704||id==1705)c.visual.translationGap=adjust(c.visual.translationGap,id==1704?-2:2,0,64);
 else if(id==1706)c.visual.translationFollow=!c.visual.translationFollow;
 else if((id>=1720&&id<=1727)||(id>=1730&&id<=1737)){const uint32_t colors[]={0xf7e1d7,0xffffff,0xff99cc,0x70d6ff,0xffcc66,0x99ffcc,0xc5a3ff,0xff8855};if(id<1730){c.visual.translationColor=colors[id-1720];c.visual.translationFollow=false;}else c.visual.highlight=colors[id-1730];}
 else if(id>=1740&&id<=1744)c.visual.exit=int(id-1740);
 else if(id==1750)c.visual.tone=!c.visual.tone;else if(id==1751)c.visual.dynamicGlow=!c.visual.dynamicGlow;else if(id==1756)c.visual.wallEffects=!c.visual.wallEffects;
 else if(id==1752||id==1753)c.visual.pending=adjust(c.visual.pending,id==1752?-.1f:.1f,.1f,1);else if(id==1754||id==1755)c.visual.sung=adjust(c.visual.sung,id==1754?-.1f:.1f,.1f,1);
 else if(id==1760)c.visual.smoothScale=!c.visual.smoothScale;else if(id==1761||id==1762)c.visual.smoothMs=std::clamp(c.visual.smoothMs+(id==1761?-50:50),50,1000);
 else if(id==1777)c.visual.softEntrance=!c.visual.softEntrance;else if(id==1770)c.visual.bob=!c.visual.bob;else if(id==1771||id==1772)c.visual.bobPeriod=adjust(c.visual.bobPeriod,id==1771?-.2f:.2f,.2f,20);else if(id==1773||id==1774)c.visual.bobAmount=adjust(c.visual.bobAmount,id==1773?-.001f:.001f,0,.05f);else if(id==1775||id==1776)c.visual.popStrength=adjust(c.visual.popStrength,id==1775?-.1f:.1f,0,1.5f);
 else if(id==1780||id==1781)c.visual.originalSize=adjust(c.visual.originalSize,id==1780?-.05f:.05f,.5f,2);else if(id==1782||id==1783)c.visual.originalOpacity=adjust(c.visual.originalOpacity,id==1782?-.1f:.1f,.1f,1);else if(id==1784||id==1785)c.lineWidthScale=adjust(c.lineWidthScale,id==1784?-.1f:.1f,.5f,4);else if(id==1786||id==1787)c.visual.metadataSize=adjust(c.visual.metadataSize,id==1786?-.05f:.05f,.4f,1.5f);else return nullptr;
 changeSettings(c);return nullptr;}
 if(id==27){positionPreview=true;positionPreviewMotion=true;return positionHome(c);}
 if(id==23||id==2000){positionPreview=true;if(id==23)positionPreviewMotion=false;return positionHome(c);}
 if(id==2006){positionPreview=true;positionPreviewMotion=!positionPreviewMotion.load();return positionHome(c);}
 if(id>=3200&&id<=3203){positionPreview=true;return positionAxisMenu(c,2+MaxLyricSlots,int(id-3200));}
 if(id==2001||id==2002){positionPreview=true;return positionGroup(c,id==2001);}
 if(id==2003){positionPreview=true;std::string rows;for(int i=1;i<=MaxLyricSlots;++i)rows+=item(std::to_string(i)+u8" 个歌词位置",2200+i);return page(u8"歌词位置数量（依次轮换）",rows+item(u8"返回歌词位置",2001)+previewExitRows());}
 if(id==2004||id==2005){positionPreview=true;auto defaults=ComponentLayout{};if(id==2004){defaults.lyricCount=c.layout.lyricCount;c.layout=defaults;}else c.layout.lyrics=defaults.lyrics;changeSettings(c);return positionHome(c);}
 if(id>=2201&&id<=2209){positionPreview=true;c.layout.lyricCount=int(id-2200);changeSettings(c);return positionGroup(c,true);}
 if(id>=2100&&id<2100+2+MaxLyricSlots){positionPreview=true;return componentMenu(c,int(id-2100));}
 if(id>=2300&&id<2300+2+MaxLyricSlots){positionPreview=true;int index=int(id-2300);component(c.layout,index)=component(ComponentLayout{},index);changeSettings(c);return componentMenu(c,index);}
 if(id>=3000&&id<=3103){int index=int(id-3000)/10,axis=int(id-3000)%10;if(index>=2+MaxLyricSlots||axis>3)return nullptr;positionPreview=true;return positionAxisMenu(c,index,axis);}
 if(id>=20000&&id<=31304){int code=int(id-20000),index=code/1000,axis=code%1000/100,choice=code%100;if(index>2+MaxLyricSlots||axis>3||choice>4)return nullptr;positionPreview=true;if(index==2+MaxLyricSlots)adjustLyricGroup(c.layout,axis,choice);else adjustPosition(c.layout,index,axis,choice);changeSettings(c);return positionAxisMenu(c,index,axis);}
 positionPreview=false;
 if(id==847){followAction(id);c.autoFollow.enabled=false;c.enabled=true;changeSettings(c);return nullptr;}
 if(id==890)return visualMenu(c);
 if(id==891){std::string rows;for(int i=0;i<5;++i)rows+=item(chroma::name(i),120000+i);return page(u8"着色方式",rows);}
 if(id==892){std::string rows;for(int i=0;i<4;++i)rows+=item(chroma::palette(i).name,120020+i);return page(u8"新增视觉配色",rows);}
 if(id>=120000&&id<=120023){if(id<=120004){c.colorEffect=int(id-120000);}else if(id>=120020)c=applyChromaPalette(c,int(id-120020));else if(id==120010||id==120011)c.colorAmount=float(std::clamp(int(std::lround(c.colorAmount*10))+(id==120010?-1:1),0,10))/10;else if(id==120012||id==120013)c.colorSpeed=float(std::clamp(int(std::lround(c.colorSpeed*10))+(id==120012?-1:1),0,20))/10;else return nullptr;changeSettings(c);return nullptr;}
 if(id==819)return movementMenu(c);
 if(id==879){std::string rows;for(int i=0;i<5;++i)rows+=item(std::string(c.moveCurve==i?u8"当前 · ":"")+movement::name(i),110020+i);return page(u8"共享移动曲线 · "+std::string(movement::name(c.moveCurve)),rows);}
 if(id==870)return automaticMenu(c);
 if(id>=871&&id<=874)return automaticCategoryMenu(c,int(id-871));
 if(id==875)return automaticAimMenu(c);
 if(id>=100000&&id<100512){size_t index=id-100000;if(index<autoTypes.size()){auto key=autoTypes[index].key;bool enable=!autoRule(c.autoFollow,key);setAutoRule(c.autoFollow,key,enable);if(enable)c.autoFollow.enabled=true;changeSettings(c);}return nullptr;}
 if(id>=110000&&id<=110033){
 if(id==110000)c.autoFollow.enabled=!c.autoFollow.enabled;
 else if(id==110001){autofollow::discover(autoTypes,*std::atomic_load(&source_entities::snapshot),c.autoFollow);autofollow::toggleGroup(autoTypes,c.autoFollow);}
 else if(id==110002){c.autoFollow.rules.clear();c.autoFollow.enabled=false;}
 else if(id==110003||id==110004)c.autoFollow.range=std::clamp(c.autoFollow.range+(id==110003?-100.f:100.f),100.f,4000.f);
 else if(id==110005||id==110006){auto key=aimedAutoKey();if(key.empty())return nullptr;setAutoRule(c.autoFollow,key,id==110005);if(id==110005)c.autoFollow.enabled=true;}
 else if(id==110010)c.entitySmooth=!c.entitySmooth;
 else if(id==110011)c.lyricMove=!c.lyricMove;
 else if(id==110013||id==110014)c.moveMs=std::clamp(c.moveMs+(id==110013?-100:100),100,2000);
 else if(id>=110030){autofollow::discover(autoTypes,*std::atomic_load(&source_entities::snapshot),c.autoFollow);autofollow::toggleGroup(autoTypes,c.autoFollow,int(id-110030));}
 else if(id>=110020&&id<=110024)c.moveCurve=int(id-110020);
 else return nullptr;
 changeSettings(c);return nullptr;
 }
 if(id==810)return followMenu();
 if(id==811){std::string rows;for(unsigned i=0;i<follow::FilterCount;++i)rows+=item(follow::filterName(follow::Filter(i)),825+i);return page(u8"跟随目标筛选",rows);}
 if(id==812)return followLayoutMenu();
 if(id==818)return followBobMenu();
 if(id>=8600&&id<=8605){auto f=*std::atomic_load(&followSettings);if(id==8600)f.bobEnabled=!f.bobEnabled;else if(id==8605){f.bobEnabled=false;f.bobPeriod=.5f;f.bobAmplitude=1;}else follow::adjustBob(f,id<=8602,id%2?-1:1);setFollow(f);return nullptr;}
 if(id>=813&&id<=816)return followLayoutAxisMenu(int(id-813));
 if(id==817||(id>=8500&&id<=8534)){auto f=*std::atomic_load(&followSettings);if(id==817){f.offset={0,0,32};f.size=1;}else{auto code=int(id-8500);follow::adjustLayout(f,code/10,code%10);}setFollow(f);return nullptr;}

 if((id>=820&&id<825+follow::FilterCount)||(id>=840&&id<=846)){followAction(id);return nullptr;}
 #if DANGO_DIAGNOSTICS
 if(id==800){auto frame=std::atomic_load(&source_entities::snapshot);return page(u8"实体接口 · 只读诊断",item(menus::value(u8"定时采集",on(source_entities::enabled.load())),801)+item(u8"立即导出当前快照",802)+item(menus::value(u8"已识别实体",std::to_string(frame->records.size())),0)+item(menus::value(u8"扫描条目",std::to_string(frame->occupied)),0)+item(menus::value(u8"已写帧",std::to_string(source_entities::fileFrames.load())),0)+item(menus::value(u8"状态",frame->status),0)+item(u8"输出目录："+directory.u8string(),0)+item(u8"当前为网络坐标，不是骨骼或渲染姿态",0));}
 if(id==801){source_entities::enabled=!source_entities::enabled.load();if(source_entities::enabled.load())source_entities::resetRequested=true;return nullptr;}
 if(id==802){source_entities::dumpRequested=true;wake.notify_all();return nullptr;}
 #endif
 if(id==727){c.wallIndependentTiming=!c.wallIndependentTiming;changeSettings(c);return wallOptionsMenu();}
 if(id==726){c.wallFloorFollow=!c.wallFloorFollow;changeSettings(c);return menuPage(menus::wallAppearance(c));}
 if(id==30)return wallMenu();
 if(id==711)return wallOptionsMenu();
 if(id>=700&&id<=719){
 if(id==700)c.wallEnabled=!c.wallEnabled;
 else if(id==701){c.wallEnabled=true;source_walls::placeAt=GetTickCount64()+3000;}
 else if(id==702)c.wallLiveLyrics=!c.wallLiveLyrics;
 else if(id==703)c.wallBackdrop=!c.wallBackdrop;
 else if(id==704){source_walls::clearRequested=true;return wallMenu();}
 else if(id==705)c.wallDebug=!c.wallDebug;
 else if(id>=706&&id<=708)c.wallSize=int(id-706);
 else if(id==709)c.wallAutomatic=!c.wallAutomatic;
 else if(id==710)c.wallFallback=!c.wallFallback;
 else if(id==712)c.wallSize=(c.wallSize+1)%3;
 else if(id==713)c.wallCapacity=c.wallCapacity>=8?2:(c.wallCapacity/2+1)*2;
 else if(id==714)c.wallRange=c.wallRange<600?600:c.wallRange<900?900:300;
 else if(id==715)c.wallSpacing=c.wallSpacing<140?140:c.wallSpacing<220?220:80;
 else if(id==716){if(!c.wallIndependentTiming){c.wallLingerMs=c.lingerMs;c.wallFadeMs=c.transition;}c.wallIndependentTiming=true;c.wallLingerMs=c.wallLingerMs<2000?2000:c.wallLingerMs<4000?4000:c.wallLingerMs<8000?8000:0;}
 else if(id==718)c.wallReuse=!c.wallReuse;
 else if(id==719)c.wallSurface=1-c.wallSurface;
 else if(id==717){if(!c.wallIndependentTiming){c.wallLingerMs=c.lingerMs;c.wallFadeMs=c.transition;}c.wallIndependentTiming=true;c.wallFadeMs=c.wallFadeMs==0?500:c.wallFadeMs<1000?1000:c.wallFadeMs<2000?2000:0;}
 changeSettings(c);return id>=712&&id<=717?wallOptionsMenu():wallMenu();}
 if(id==9600){std::string rows=item(u8"一起听（总开关）",9602)+item(u8"同局玩家与插件发现",9650);
 #if DANGO_DIAGNOSTICS
 rows+=item(u8"落雪 API 与搜索回调测试",9601)+item(u8"Steam 通信测试",9603);
 #endif
 return page(u8"一起听（实验，默认关闭）",rows);}
 #if DANGO_DIAGNOSTICS
 if(id==9601){auto result=std::atomic_load(&syncStatus);if(!result->lxActive||c.musicSource>1||c.demo||result->sourceRevision!=c.playbackSourceRevision)return page(u8"播放控制仅支持 LX",item(u8"选择 LX 本地 API",9500));return page(u8"落雪 API 与搜索回调测试",item(u8"播放",9620)+item(u8"暂停",9621)+item(u8"停止（暂停并归零）",9622)+item(u8"跳转到 0 秒",9623)+item(u8"跳转到 30 秒",9624)+item(u8"向后跳转 10 秒",9625)+item(u8"跳转到歌曲中间",9626)+item(u8"搜索并播放当前曲目（Scheme 测试）",9627)+item(u8"回调："+result->control+" / "+result->search,0));}
 #endif
 if(id==9602){auto result=std::atomic_load(&syncStatus);bool lx=result->lxActive&&result->sourceRevision==c.playbackSourceRevision&&!c.demo&&c.musicSource<=1;bool active=c.sync.enabled&&lx;bool retry=active&&c.sync.apply&&c.sync.autoSearch&&result->role=="Follower"&&result->host;
 auto state=[&](bool value){return active?on(value):std::string(u8"已停用");};return page(u8"一起听 · 仅 LX · 当前 "+result->activeSource,
 item(menus::value(u8"一起听总开关",on(c.sync.enabled))+(!lx?u8"（当前来源不可参与）":""),(lx||c.sync.enabled)?9630:0,true)+item(menus::value(u8"自动发现同局玩家",state(c.sync.discover)),active?9634:0,true)+item(menus::value(u8"自动搜索与切歌",state(c.sync.autoSearch)),active?9635:0,true)+item(menus::value(u8"应用房主进度",state(c.sync.apply)),active?9631:0,true)+item(u8"我来当房主（后声明覆盖）",active?9633:0,true)+item(u8"同局玩家名单",9650)+item(menus::value(u8"漂移阈值",std::to_string(c.sync.threshold)+"ms"),active?9632:0,true)+item(u8"重新搜索房主歌曲（需跟随、搜索与进度应用）",retry?9637:0,true)+item(active?u8"状态："+result->role+" / "+result->progress:u8"状态：未启动插件联机链路，不查询玩家",0));}
 if(id==9650){auto result=std::atomic_load(&syncStatus);bool active=c.sync.enabled&&c.sync.discover&&result->lxActive&&result->sourceRevision==c.playbackSourceRevision&&!c.demo&&c.musicSource<=1;if(!active)return page(u8"同局玩家名单 · 未查询",item(u8"一起听或自动发现已停用；此页面不触发 Steam/P2P",0));std::string rows=item(u8"重新探测未响应玩家",9636)+item(u8"本机："+(result->identity?std::to_string(result->identity):u8"等待绑定"),0);for(auto& player:result->members)rows+=item(player,0);rows+=item(u8"发现状态："+result->roster,0)+item(u8"房主："+std::to_string(result->host),0)+item(u8"通信："+result->network,0);return page(u8"同局玩家（最多三人）",rows);}

 #if DANGO_DIAGNOSTICS
 if(id==9603){auto result=std::atomic_load(&syncStatus);return page(u8"Steam 通信测试（不控制音乐）",item(u8"绑定 / 检查 Steam 接口",9640)+item(u8"当前 SteamID 自指收发",9641)+item(u8"Steam CreateSocketPair 双端测试",9643)+item(u8"虚拟多玩家模拟："+result->simulated,9644)+item(u8"本机："+std::to_string(result->identity)+" / "+result->network,0)+item(u8"自指："+result->self,0)+item(u8"本地双端："+result->pair,0));}
 if(id>=9620&&id<=9627){auto gate=std::atomic_load(&syncStatus);if(c.demo||c.musicSource>1||!gate->lxActive||gate->sourceRevision!=c.playbackSourceRevision)return nullptr;auto music=std::atomic_load(&snapshot);sync::Request request;request.command.expectedTrack=music->key;request.command.sourceRevision=c.playbackSourceRevision;request.command.sourceEpoch=gate->sourceEpoch;request.command.action=id==9620?lx::Action::Play:id==9621?lx::Action::Pause:id==9622?lx::Action::Stop:lx::Action::Seek;request.command.position=id==9624?30000:id==9625?std::min(music->position+10000,music->duration):id==9626?music->duration/2:0;if(id==9627){request.action=7;request.track=sync::song(*music);}syncRequests.push(request);wake.notify_all();return nullptr;}
 if(id==9642)return nullptr;
 if(id>=9640&&id<=9644){sync::Request request;request.action=id==9640?4:id==9644?5:int(id-9640);syncRequests.push(request);wake.notify_all();return nullptr;}
 #endif
 if(id==9630){c.sync.enabled=!c.sync.enabled;c.sync.apply=c.sync.enabled;if(c.sync.enabled)c.sync.discover=true;changeSettings(c);return nullptr;}
 if(id==9631){c.sync.apply=!c.sync.apply;changeSettings(c);return nullptr;}
 if(id==9632){c.sync.threshold=c.sync.threshold==350?700:c.sync.threshold==700?150:350;changeSettings(c);return nullptr;}
 if(id==9633){if(!c.sync.enabled)return nullptr;auto gate=std::atomic_load(&syncStatus);if(c.musicSource>1||c.demo||!gate->lxActive)return nullptr;c.sync.enabled=c.sync.apply=c.sync.discover=true;changeSettings(c);sync::Request request;request.action=6;syncRequests.push(request);wake.notify_all();return nullptr;}
 if(id==9634){if(!c.sync.enabled)return nullptr;c.sync.discover=!c.sync.discover;if(!c.sync.discover)c.sync.enabled=c.sync.apply=false;changeSettings(c);return nullptr;}
 if(id==9635){c.sync.autoSearch=!c.sync.autoSearch;changeSettings(c);return nullptr;}
 if(id==9636||id==9637){sync::Request request;request.action=id==9636?8:9;syncRequests.push(request);wake.notify_all();return nullptr;}
 if(id==9500){std::string rows;for(int i:{0,1,3,8})rows+=item(std::string(c.musicSource==i?u8"当前 · ":"")+media::sourceName(i),9510+i);auto music=std::atomic_load(&snapshot);rows+=item(u8"状态："+music->message,0);return page(u8"音乐来源",rows);}
 if(id==9510||id==9511||id==9513||id==9518){c.musicSource=int(id-9510);c.demo=false;changeSettings(c);return nullptr;}
 if(id==24)return diagnosticMenu();
 if(id==20)return displayMenu(c);
 if(id==21)return colorMenu(c);
 if(id==22)return animationMenu(c);
 if(id==35)return menuPage(menus::more());
 if(id==36)return menuPage(menus::world(c));
 if(id==37)return menuPage(menus::metadata(c));
 if(id==38)return menuPage(menus::timing(c));
 if(id==39)return menuPage(menus::wallAppearance(c));
 if(id==33)return page(u8"复用距离上限 · "+positionValue(c.reuseDistanceFactor)+u8" × 各歌词配置距离",item("1x",620)+item("1.5x",621)+item("2x",622)+item(u8"3x（默认）",623)+item("4x",624)+item("5x",625)+item("10x",626));
 if(id==31)return page(u8"单行长度（不改变字号和距离） · "+positionValue(c.lineWidthScale)+"x",item("0.75x",600)+item(u8"1x（默认）",601)+item("1.5x",602)+item("2x",603)+item("3x",604)+item("4x",605)+item(u8"返回主菜单",0));
 if(id==19)return page(u8"长句回到当前视野 · "+reanchorSeconds(c.reanchorMs)+u8" 秒",item(u8"关闭",580)+item(u8"每 3 秒",581)+item(u8"每 5 秒",582)+item(u8"每 10 秒",583)+item(u8"自定义秒数（当前 "+reanchorSeconds(c.reanchorMs)+u8" 秒）",34));
 if(id==34)return page(u8"自定义回归间隔 · "+reanchorSeconds(c.reanchorMs)+u8" 秒",item(u8"-10 秒",584)+item(u8"-1 秒",585)+item(u8"-0.1 秒",586)+item(u8"+0.1 秒",587)+item(u8"+1 秒",588)+item(u8"+10 秒",589)+item(u8"重设为 3 秒",590)+item(u8"关闭回归",591)+item(u8"范围 0.1～300 秒；0 为关闭",0));
 if(id==10){std::string rows;for(int i=0;i<6;++i)rows+=item(presetName(i),100+i);return page(std::string(u8"原有六套配色 · ")+visual::paletteLabel(c),rows);}
 if(id==11||id==12)return menuPage(menus::palette(c,id==12));
 if(id==40||id==41)return menuPage(menus::channels(c,id==41));
 if(id>=400&&id<=402)return channelMenu(c,false,unsigned(id-400));if(id>=410&&id<=412)return channelMenu(c,true,unsigned(id-410));
 if(id==13)return page(u8"显字动画速度 · "+positionValue(c.animationSpeed)+u8"x（不改变歌曲进度）",item("0.5x",500)+item("0.75x",501)+item("1x",502)+item("1.5x",503)+item("2x",504));
 if(id==14)return page(u8"退场耗时 · "+std::to_string(c.transition)+" ms",item("0 ms",525)+item("200 ms",520)+item("400 ms",521)+item("700 ms",522)+item("1000 ms",523)+item("1500 ms",524));
 if(id==15)return page(u8"换句后额外停留 · "+std::to_string(c.lingerMs)+" ms",item("0 ms",540)+item("500 ms",541)+item("1000 ms",542)+item("1500 ms",543)+item("2000 ms",544));
 if(id==16)return page(menus::value(u8"同步偏移",std::to_string(c.offset)+"ms")+u8"（正值提前）",item("-100 ms",560)+item("-50 ms",561)+item("+50 ms",562)+item("+100 ms",563)+item(u8"重设为 500ms",564));
 if(id==18){saveState=1;std::atomic_store(&pendingSave,std::make_shared<const Config>(c));return page(u8"保存设置",item(u8"已提交后台保存，返回主菜单查看结果",0));}
 if(id>=100&&id<=105)c=applyColorPreset(c,int(id-100));
 else if(id>=300&&id<=317&&(id<=307||id>=310)){uint32_t colors[]={0xf7e1d7,0xffffff,0xff99cc,0x70d6ff,0xffcc66,0x99ffcc,0xc5a3ff,0xff8855};if(id>=310)c.accent=colors[id-310];else c.textColor=colors[id-300];c.presetId=-1;}
 else if(id>=10000&&id<11209){bool accent=id>=11000;unsigned encoded=unsigned(id-(accent?11000:10000)),channel=encoded/100,choice=encoded%100;if(channel>2||choice>8)return nullptr;auto& color=accent?c.accent:c.textColor;unsigned shift=(2-channel)*8;int value=int((color>>shift)&255);const int deltas[]={-16,-1,1,16};const int fixed[]={0,64,128,192,255};value=choice<4?std::clamp(value+deltas[choice],0,255):fixed[choice-4];color=(color&~(255u<<shift))|(uint32_t(value)<<shift);c.presetId=-1;changeSettings(c);return channelMenu(c,accent,channel);}
 else if(id>=500&&id<=504){float values[]={.5f,.75f,1,1.5f,2};c.animationSpeed=values[id-500];}
 else if(id==525)c.transition=0;
 else if(id>=520&&id<=524){int values[]={200,400,700,1000,1500};c.transition=values[id-520];}
 else if(id>=540&&id<=544){int values[]={0,500,1000,1500,2000};c.lingerMs=values[id-540];}
 else if(id>=620&&id<=626){const float values[]={1,1.5f,2,3,4,5,10};c.reuseDistanceFactor=values[id-620];}
 else if(id>=600&&id<=605){float values[]={.75f,1,1.5f,2,3,4};c.lineWidthScale=values[id-600];}
 else if(id>=584&&id<=589)c.reanchorMs=adjustReanchor(c.reanchorMs,int(id-584));
 else if(id==590)c.reanchorMs=3000;
 else if(id==591)c.reanchorMs=0;
 else if(id>=580&&id<=583){int values[]={0,3000,5000,10000};c.reanchorMs=values[id-580];}
 else if(id>=560&&id<=564){int values[]={-100,-50,50,100};c.offset=id==564?500:std::clamp(c.offset+values[id-560],-10000,10000);}
 else switch(id){case 32:c.fallbackReveal=!c.fallbackReveal;break;case 28:c.progressiveReveal=!c.progressiveReveal;break;case 29:c.reuseVisibleAnchor=!c.reuseVisibleAnchor;break;case 26:c.pop=c.wiggle=true;c.wiggleFrequency=8;c.wiggleAmount=.8f;c.animationSpeed=1;break;case 1:c.enabled=!c.enabled;break;case 2:c.translation=!c.translation;break;case 3:c.wiggle=!c.wiggle;break;case 4:c.pop=!c.pop;break;case 5:c.showTitle=!c.showTitle;break;case 6:c.showArtist=!c.showArtist;break;case 7:c.worldLyrics=!c.worldLyrics;break;case 8:c.glow=!c.glow;c.presetId=-1;break;case 9:c.keepAway=!c.keepAway;break;default:return nullptr;}
 changeSettings(c);
 if(id==2||id==5||id==6||id==7||id==9||id==29|| (id>=580&&id<=583))return displayMenu(c);
 if(id==3||id==4||id==26||id==28||id==32||(id>=500&&id<=544))return animationMenu(c);
 if(id==8||(id>=300&&id<=317))return colorMenu(c);
 return rootMenu(false);
}
const char* menuAction(void* argument){
 lifetime::Guard guard;if(!guard)return nullptr;
 auto id=reinterpret_cast<uintptr_t>(argument);if(!build::diagnostics&&build::diagnosticAction(id))return nullptr;auto result=menuActionImpl(argument);
 if(!hud::opensChild(id)&&id){auto c=*std::atomic_load(&settings);std::string text=u8"设置已实时应用";
 auto status=[&](const char* label,bool value){text=std::string(label)+(value?u8"：已开启":u8"：已关闭");};
 switch(id){case 847:case 820:case 821:case 822:case 823:case 824:case 825:case 826:case 827:case 828:case 829:case 830:case 831:case 832:case 833:case 840:case 841:case 842:case 843:case 844:case 845:case 846:text=followNotice.empty()?u8"实体跟随设置已应用":followNotice;break;case 801:status(u8"实体诊断采集",source_entities::enabled.load());break;case 802:text=u8"已请求后台导出当前实体快照";break;case 1:status(u8"歌词显示",c.enabled);break;case 2:status(u8"翻译",c.translation);break;case 3:status(u8"抖动",c.wiggle);break;case 4:status(u8"弹跳",c.pop);break;case 5:status(u8"歌名",c.showTitle);break;case 6:status(u8"作者",c.showArtist);break;case 7:status(u8"世界歌词",c.worldLyrics);break;case 8:status(u8"柔光",c.glow);break;case 9:status(u8"靠近后退（悬浮世界歌词）",c.keepAway);break;case 28:status(u8"按演唱进度显字",c.progressiveReveal);break;case 29:status(u8"沿用可见锚点",c.reuseVisibleAnchor);break;case 32:text=c.fallbackReveal?u8"无逐字时间轴：估算渐显":u8"无逐字时间轴：整句显示";break;case 18:case 2098:text=u8"已提交保存设置";break;case 2099:text=u8"已结束位置预览";break;case 700:status(u8"场景挂画",c.wallEnabled);break;case 702:text=c.wallLiveLyrics?u8"挂画内容：歌词轮换":u8"挂画内容：固定示例";break;case 703:status(u8"挂画背景",c.wallBackdrop);break;case 705:status(u8"挂画调试标识",c.wallDebug);break;case 709:text=c.wallAutomatic?u8"自动寻找墙面":u8"手动挂画轮换";break;case 710:status(u8"新句无墙面时固定世界歌词",c.wallFallback);break;case 704:text=u8"已请求清空挂画，下一句重新寻找墙面";break;default:break;}
 if(id==71004)text=u8"字体列表已刷新";
 if(id==71005)text=u8"已恢复默认字体";
 if((id>=72000&&id<72512)||(id>=73000&&id<73512))text=u8"已选择字体： "+c.lyricFont.face;
 if(id==9751)text=externalCameraTest.load()?u8"运镜已启动，关闭菜单后等待接管":u8"运镜已关闭";
 if(id==9756)text=c.cinematicKeepFreeCamera?u8"接管后保留自由相机":u8"接管后恢复原生视角";
 if(id==9752)text=c.cinematicLyrics?u8"歌词联动已开启":u8"歌词联动已关闭";
 if(id==6900)text=u8"已恢复默认外观，布局与收藏保留；有改动请保存设置";
 if(id==6901)text=u8"已恢复全部设置，联机关闭、收藏保留；请保存设置";
 if(id==6902)text=u8"已取消恢复设置";
 if(id==6000)text=std::string(u8"预设应用范围：")+catalog::scopeName(presetScope);
 if(id>=6100&&id<6117)text=u8"已应用 "+catalog::theme(unsigned(id-6100)).at("name").get<std::string>()+" · "+catalog::scopeName(presetScope);
 if(id>=9620&&id<=9627)text=u8"已提交后台控制请求，请查看回调结果";
 if(id>=9640&&id<=9644)text=u8"已提交后台测试，请查看结果";
 if(id>=9510&&id<=9518)text=std::string(u8"音乐来源：")+media::sourceName(c.musicSource);
 if(id>=100&&id<=105)text=std::string(u8"预设：")+presetName(c.presetId);
 if(id>=10000&&id<11209)text=std::string(id>=11000?u8"光晕颜色：":u8"正文颜色：")+colorText(id>=11000?c.accent:c.textColor);
 if(id>=2201&&id<=2209)text=u8"歌词位置数量："+std::to_string(c.layout.lyricCount);
 if(id>=20000&&id<=31304){int code=int(id-20000),index=code/1000,axis=code%1000/100;const char* labels[]={u8"左右",u8"高度",u8"距离",u8"大小"};if(index<=2+MaxLyricSlots&&axis<4){auto p=index==2+MaxLyricSlots?c.layout.lyrics[0]:component(c.layout,index);text=(index==2+MaxLyricSlots?std::string(u8"全部歌词"):componentName(index))+labels[axis]+u8"："+positionValue(positionAxis(p,axis),axis<2);}}
 if(id>=500&&id<=504)text=u8"动画速度："+positionValue(c.animationSpeed)+"x";
 if(id>=520&&id<=525)text=u8"退场耗时："+std::to_string(c.transition)+"ms";
 if(id>=540&&id<=544)text=u8"换句额外停留："+std::to_string(c.lingerMs)+"ms";
 if(id==712){const char* sizes[]={u8"小80×28",u8"中120×40",u8"大180×60"};text=std::string(u8"新挂画尺寸：")+sizes[c.wallSize];}
 if(id>=620&&id<=626)text=u8"复用距离上限："+positionValue(c.reuseDistanceFactor)+u8" × 各歌词配置距离";
 if(id>=600&&id<=605)text=u8"单行长度："+positionValue(c.lineWidthScale)+"x";
 if(id>=580&&id<=591)text=c.reanchorMs>0?u8"长句回归间隔："+reanchorSeconds(c.reanchorMs)+u8" 秒":u8"长句回归：已关闭";
 if(id>=560&&id<=564)text=u8"同步偏移："+std::to_string(c.offset)+"ms";
 if(id==713)text=u8"最多挂画："+std::to_string(c.wallCapacity);
 if(id==714)text=u8"搜索距离："+std::to_string(int(c.wallRange));
 if(id==715)text=u8"挂画间距："+std::to_string(int(c.wallSpacing));
 if(id==716)text=u8"旧句停留："+std::to_string(c.wallLingerMs)+"ms";
 if(id==726)text=c.wallFloorFollow?u8"地面文字随视角转向：开":u8"地面文字随视角转向：关";
 if(id==718)text=c.wallReuse?u8"无新表面时按顺序复用已有挂画":u8"挂画复用已关闭";
 if(id==719)text=c.wallSurface?u8"放置表面：地面":u8"放置表面：墙面";
 if(id==717)text=u8"淡出时间："+std::to_string(c.wallFadeMs)+"ms";
 std::atomic_store(&menuNotice,std::make_shared<const MenuNotice>(MenuNotice{uint64_t(now()),text}));}
 return hud::callbackResult(id,result);
}
std::string buildNativeMenu(uintptr_t id){
 selectPreviewPage(id);
 if(!build::diagnostics&&build::diagnosticAction(id))return {};
 source_entities::browseRequested=id==5410||id==5420||id==810||id==811||(id>=870&&id<=875);
 followPositionPreview=navigation::followPreview(id);
 if(!id)return rootMenu(false);
 if(id==24)return diagnosticMenu(false);
 auto result=menuActionImpl(reinterpret_cast<void*>(id));return result?result:std::string{};
}
void activateNativeMenu(uintptr_t id){menuAction(reinterpret_cast<void*>(id));}
void closeNativeMenu(){fontPreview=false;worldFollowPreview=false;followPositionPreview=false;positionPreview=false;positionPreviewMotion=false;wallPositionPreview=false;source_entities::browseRequested=false;}
void updateHudAppearance(const hud::Appearance& appearance){std::lock_guard<std::mutex> lock(settingsMutex);auto c=*std::atomic_load(&settings);c.hud=appearance;changeSettings(c);}
std::string nativeMenuNotice(){auto notice=std::atomic_load(&menuNotice);auto tick=uint64_t(now());return tick>=notice->tick&&tick-notice->tick<2000?notice->text:std::string{};}
const char* openNativeMenu(void*){lifetime::Guard guard;if(!guard)return nullptr;nativeHud.open();return nullptr;}
const char* nativeEntryMenu(){static std::string entry;char callback[32];std::snprintf(callback,sizeof(callback),"0x%lx",static_cast<unsigned long>(reinterpret_cast<uintptr_t>(&openNativeMenu)));entry="\"L4D2DangoMusic\" { \"打开歌词控制面板\" { \"callback\" \""+std::string(callback)+"\" \"user_data\" \"0x0\" } }";return entry.c_str();}
const char* rootMenu(bool title){if(!title)worldFollowPreview=false;if(title)return "L4D2DangoMusic 1.2.3-rc1";positionPreview=false;positionPreviewMotion=false;wallPositionPreview=false;auto c=*std::atomic_load(&settings);auto saved=std::atomic_load(&savedSettings);auto state=saveState.load();bool saving=state==1||bool(std::atomic_load(&pendingSave));return menuPage(catalog::root(c,menus::saveLabel(c,saved?*saved:Config{},saving,state<0,bool(saved)),(std::atomic_load(&followSettings)->enabled||c.autoFollow.enabled)));}

// One session; explicit camera OFF ends it. Permission OFF instead waits
// for reauthorization, then a fresh session starts. No stale poses survive.
void resetExternalCameraLocked(bool release,bool disarm){
 if(release&&externalCameraInitialized)(void)visualcamera::request(false);
 if(disarm)externalCameraTest=false;
 externalCameraInitialized=false;externalCameraActive=false;appliedAfkIdle=appliedNativeOnInput=-1;
 externalCameraLastFrame=0;externalCameraEpoch=0;
 externalCameraTrace=nullptr;externalCameraTraceProbed=false;
 externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cinematicTrackAt=0;cinematicMissingSince=0;cinematicBlockedSince=0;cameraActor.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicPathBlocked=false;cinematicDynamicPanel=false;cinematicActor.reset();cinematicCharacter.reset();cinematicActorFresh=false;cinematicSampleAt=0;cinematicLastMissingLog=cinematicLastViewMismatchLog=0;cinematicPanels={};cinematicVisibilityAt=0;cinematicGround.reset();cinematicGroundKey.clear();
 std::atomic_store(&cinematicLyricShot,std::make_shared<const CinematicLyricShot>());
}
void stopExternalCameraTest(){
 std::lock_guard<std::mutex> lock(externalCameraMutex);
 resetExternalCameraLocked(true,true);
}
void startExternalCameraTest(){
 std::lock_guard<std::mutex> lock(externalCameraMutex);
 resetExternalCameraLocked(true,false);
 nextAfkIdlePoll=0;externalCameraTest=true;
}
unsigned cinematicTraceBudget=0;
bool cinematicPathClear(Vec3 from,Vec3 to){
 if(!externalCameraTrace||!wall::finite(from)||!wall::finite(to)||cinematicTraceBudget<7)return false;
 // Preserve the old logical planning budget (7 units per path), even though
 // one verified sweep replaces the seven individual queries.
 cinematicTraceBudget-=7;
 trace::Result result;
 if(!source_walls::castHull(externalCameraTrace,from,to,result)){
  externalCameraTrace=nullptr;note("Cinematic hull rejected; rotation-only fallback");return false;
 }
 return !result.startSolid&&!result.allSolid&&result.fraction>=.999f;
}
// Actor identity and network origin are independent of the detached eye.
cinematic::Actor readCinematicActor(const GameCameraFrame& frame,uint64_t at){
 if(cinematicSampleAt&&at>=cinematicSampleAt&&at-cinematicSampleAt<33)return cinematicActorFresh?cinematicActor.value:cinematic::Actor{};
 cinematicSampleAt=at;cinematicActorFresh=false;
 const int index=source_roster::localIndex();
 const uint32_t local=index>0?unsigned(index):0xffffffffu;
 auto f=index>0?source_entities::captureLocal(frame,local):inventory::Frame{};
 const auto previous=cinematicActor.value.ready?cinematicActor.value.handle:0xffffffffu;
 const auto* r=cinematic::subject(f,local,previous,cinematicCharacter);
 if(!r&&previous!=0xffffffffu&&(previous&4095u)!=local){
  auto prior=source_entities::captureLocal(frame,previous&4095u,previous);
  if(!prior.records.empty()){f.records.push_back(std::move(prior.records.front()));r=cinematic::subject(f,local,previous,cinematicCharacter);}
 }
 if(!r&&!cinematicCharacter&&!f.records.empty()&&f.records.front().observerTarget){
  const auto target=*f.records.front().observerTarget;
  if(target!=0xffffffffu&&(target&4095u)!=local&&target!=previous){
   auto observed=source_entities::captureLocal(frame,target&4095u,target);
   if(!observed.records.empty()){f.records.push_back(std::move(observed.records.front()));r=cinematic::subject(f,local,previous,cinematicCharacter);}
  }
 }
 if(!r){
  // Only scan player slots, not thousands of props or infected.
  const auto count=source_roster::maxClients();
  if(count>0)f=source_entities::capturePlayers(frame,unsigned(count));
  r=cinematic::subject(f,local,previous,cinematicCharacter);
 }
 if(!r)return {};
 if(r->character&&(r->index==local||!cinematicCharacter))cinematicCharacter=r->character;
 if(previous!=r->handle)note("AFK subject "+std::to_string(previous)+" -> "+std::to_string(r->handle)+" class="+r->className+(r->index==local?" local":" spectator/bot"));
 cinematicActorFresh=true;
 return cinematicActor.sample(frame.epoch,r->handle,at,*r->networkOrigin+Vec3{0,0,38},r->networkAngles->y);
}
bool cinematicRay(Vec3 from,Vec3 to,trace::Result& hit){
 if(!externalCameraTrace)return false;
 if(!source_walls::castWorld(externalCameraTrace,from,to,hit)){externalCameraTrace=nullptr;return false;}
 return true;
}
bool cinematicSightRay(Vec3 from,Vec3 to,trace::Result& hit){
 if(!externalCameraTrace)return false;
 if(!source_walls::castSight(externalCameraTrace,from,to,hit)){externalCameraTrace=nullptr;return false;}
 return true;
}
bool cinematicActorVisible(Vec3 eye,const cinematic::Actor& actor){
 auto right=normalize(Vec3{eye.y-actor.center.y,actor.center.x-eye.x,0});
 unsigned visible=0;
 for(Vec3 sample:{actor.center,actor.center+Vec3{0,0,26},actor.center+Vec3{0,0,-20},actor.center+right*14,actor.center-right*14}){
  trace::Result hit;if(cinematicSightRay(eye,sample,hit)&&!hit.startSolid&&!hit.allSolid&&hit.fraction>=.999f)++visible;
 }
 return visible>=3;
}
cinematic::Composition findCinematicPanels(const cinematic::Actor& actor,const cinematic::Pose& camera,cinematic::Style style,uint64_t at){
 cinematic::Composition result;result.epoch=actor.epoch;result.tick=at;result.serial=++cinematicSerial;
 if(!externalCameraTrace||!cinematic::surfaceStyle(style))return result;
 const bool roof=style==cinematic::Style::Architecture;
 const float heading=actor.yaw*cinematic::pi/180.f;
 unsigned budget=220;
 auto cast=[&](Vec3 a,Vec3 b,trace::Result& r){if(!budget)return false;--budget;return cinematicRay(a,b,r);};
 // Use both a raised survey origin and the player's lower reference.
 // Elevated samples must have a verified free approach from the actor.
 const float heights[]={roof?160.f:24.f,roof?80.f:40.f,24.f};
 const float sides[]={.62f,-.62f,0.f,1.12f,-1.12f,1.8f,-1.8f};
 for(float height:heights){
  auto survey=actor.center+Vec3{0,0,height};trace::Result rise;
  if(!cast(actor.center,survey,rise)||rise.startSolid||rise.allSolid||rise.fraction<.999f)continue;
  // Prefer the direction the current camera can actually survey, when it
  // is horizontally meaningful; retain actor heading as a stable fallback.
  float h=heading;
  if(roof&&length(Vec3{camera.eye.x-actor.center.x,camera.eye.y-actor.center.y,0})>120)h=std::atan2(actor.center.y-camera.eye.y,actor.center.x-camera.eye.x);
  for(float side:sides){
   if(!budget||!externalCameraTrace)break;
   Vec3 direction{std::cos(h+side),std::sin(h+side),0};
   trace::Result hit;if(!cast(survey,survey+direction*(roof?840.f:520.f),hit)||!trace::wallHit(hit))continue;
   if(length(hit.end-actor.center)<85)continue;
   wall::Panel panel;
   if(roof){
    if(!cinematic::roofPanel(hit,actor.epoch,cast,panel))continue;
   }else{
    if(!wall::makePanel(hit.end,hit.plane.normal,180,48,actor.epoch,panel,2.f))continue;
    auto supported=panel;supported.center=panel.center-panel.normal*1.25f;
    if(!trace::supported(supported,cast))continue;
   }
   if(!result.ready){result.first=panel;result.ready=true;}
   else if(length(panel.center-result.first.center)>180&&wall::dot(panel.normal,result.first.normal)>.5f){result.second=panel;result.hasSecond=true;return result;}
  }
  if(result.ready)break; // do not spend multiple height scans for one usable composition
 }
 return result;
}
void clearCinematicComposition(bool preserveGround=false){
 cinematicPanels={};cinematicDynamicPanel=false;cinematicVisibilityAt=0;
 if(!preserveGround){cinematicGround.reset();cinematicGroundKey.clear();auto previous=std::atomic_load(&cinematicLyricShot);if(previous->panels.ready||!previous->ground.empty())std::atomic_store(&cinematicLyricShot,std::make_shared<const CinematicLyricShot>());}
}
// Aggregate only while actively owning the AFK camera; no per-query timers or idle logs.
struct AfkWorkWindow {
 uint32_t epoch=0;uint64_t start=0,last=0,frames=0,peakTraces=0;
 double elapsedUs=0,peakUs=0;
 query_stats::Counts counts;
};
struct AfkWorkSample {
 query_stats::Scope scope;
 uint32_t epoch;uint64_t at;
 std::chrono::steady_clock::time_point started=std::chrono::steady_clock::now();
 AfkWorkSample(uint32_t e,uint64_t t):epoch(e),at(t){}
 ~AfkWorkSample()noexcept{
  try{
   static thread_local AfkWorkWindow w;
   const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count();
   if(w.epoch!=epoch||!w.start||at<w.last||at-w.last>1000){w={};w.epoch=epoch;w.start=at;}
   w.last=at;++w.frames;w.elapsedUs+=us;w.peakUs=std::max(w.peakUs,us);
   w.peakTraces=std::max(w.peakTraces,scope.data.traces());w.counts.add(scope.data);
   if(at-w.start>=10000){
    const auto& c=w.counts;
    note("AFK work 10s frames="+std::to_string(w.frames)+" mean_us="+std::to_string(unsigned(w.elapsedUs/w.frames))+" max_us="+std::to_string(unsigned(w.peakUs))+
     " hull="+std::to_string(c.physical)+" sight="+std::to_string(c.optical)+" surface="+std::to_string(c.surface)+" max_queries_frame="+std::to_string(w.peakTraces)+
     " scans="+std::to_string(c.scans)+" slots="+std::to_string(c.slots)+" classified="+std::to_string(c.classified)+" excluded_hits="+std::to_string(c.skipped)+" records="+std::to_string(c.records)+
     " direct="+std::to_string(c.directQueries)+" batch_setups="+std::to_string(c.batchSetups)+" batch_queries="+std::to_string(c.batchQueries)+" batch_checks="+std::to_string(c.batchChecks)+" batch_used="+std::to_string(c.batchUsed)+
     " spatial_queries="+std::to_string(c.spatialQueries)+" spatial_objects="+std::to_string(c.spatialObjects)+" spatial_filtered="+std::to_string(c.spatialFiltered)+" spatial_audits="+std::to_string(c.spatialAudits));
    w={};w.epoch=epoch;w.start=w.last=at;
   }
  }catch(...){}
 }
};
void tickExternalCameraTest(const GameCameraFrame& frame){
 if(!externalCameraTest.load(std::memory_order_acquire))return;
 const auto pollAt=uint64_t(now());
 if(!externalCameraActive.load(std::memory_order_acquire)&&pollAt<nextAfkIdlePoll.load(std::memory_order_relaxed))return;
 std::lock_guard<std::mutex> lock(externalCameraMutex);
 if(!externalCameraTest.load())return;
 const bool wasActive=externalCameraActive.load();
 if(!wasActive){if(pollAt<nextAfkIdlePoll.load())return;nextAfkIdlePoll=pollAt+1000;}
 if(!frame.active){
  const auto state=source_camera::captureState.load();
  if(state==7)return; // demand-idle notification is not a level exit
  if(externalCameraInitialized&&externalCameraEpoch==frame.epoch&&(state==3||state==4)){
   // Invalid post-render matrices are not a map exit. Freeze planning, but
   // renew the live external view rather than issuing Request(0).
   auto api=visualcamera::resolve();L4D2VisualCameraPoseV1 hold{};hold.size=sizeof(hold);
   if(api&&api.getPose(&hold))(void)api.setPose(&hold);
   externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cinematicTrackAt=0;cinematicBlockedSince=0;cameraActor.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicPathBlocked=false;externalCameraLastFrame=0;clearCinematicComposition();return;
  }
  if(externalCameraInitialized){note("AFK map inactive state="+std::to_string(state));resetExternalCameraLocked(true,false);}return;
 }
 if(externalCameraInitialized&&externalCameraEpoch!=frame.epoch){resetExternalCameraLocked(true,false);return;}
 const auto at=uint64_t(now());const double motionAt=motionNow();
 auto config=std::atomic_load(&settings);
 if(config->cinematicStyle==0&&!config->cinematicMixedMask){if(externalCameraInitialized||externalCameraActive.load())resetExternalCameraLocked(true,false);return;}
 const auto api=visualcamera::resolve();
 L4D2VisualCameraStatusV1 status{};status.size=sizeof(status);
 if(!api||!api.getStatus(&status)||!status.external_allowed){
  if(externalCameraInitialized||wasActive){note("AFK camera waiting for Visual authorization");resetExternalCameraLocked(false,false);}
  return;
 }
 const int nativeOnInput=config->cinematicKeepFreeCamera?0:1;
 if(appliedNativeOnInput!=nativeOnInput){if(!api.setNativeOnInput(nativeOnInput)){resetExternalCameraLocked(true,false);return;}appliedNativeOnInput=nativeOnInput;}
 if(externalCameraInitialized&&appliedAfkIdle!=config->cinematicIdleSeconds){if(api.setInitialIdle(unsigned(config->cinematicIdleSeconds)))appliedAfkIdle=config->cinematicIdleSeconds;}
 if(externalCameraInitialized&&!status.external_requested){note("AFK runtime lease lost; feature remains armed");resetExternalCameraLocked(false,false);return;}
 if(nativeHud.isOpen()&&!status.camera_active){
  if(externalCameraInitialized)resetExternalCameraLocked(true,false);
  return; // first idle countdown starts AFTER closing DangoMusic menu
 }
 if(!externalCameraInitialized){
  if(!api.setInitialIdle(unsigned(config->cinematicIdleSeconds))||!api.setActive(1))return;
  externalCameraInitialized=true;externalCameraEpoch=frame.epoch;appliedAfkIdle=config->cinematicIdleSeconds;
  note("AFK camera armed; native gameplay stays active until idle");
  status.owner=L4D2VISUAL_CAMERA_OWNER_NATIVE;
 }
 L4D2VisualCameraPoseV1 actual{};actual.size=sizeof(actual);
 if(!api.getPose(&actual)){
  externalCameraActive=false;if(wasActive){externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cinematicTrackAt=0;cinematicBlockedSince=0;cameraActor.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicPathBlocked=false;clearCinematicComposition();cinematicSampleAt=0;cinematicActorFresh=false;externalCameraLastFrame=0;nextAfkIdlePoll=pollAt+1000;}
  CameraPose view{};
  if(cameraPose(frame,view)){
   actual.origin[0]=view.eye.x;actual.origin[1]=view.eye.y;actual.origin[2]=view.eye.z;
   actual.angles[0]=std::clamp(std::atan2(-view.forward.z,std::hypot(view.forward.x,view.forward.y))*180.f/cinematic::pi,-89.f,89.f);
   actual.angles[1]=std::atan2(view.forward.y,view.forward.x)*180.f/cinematic::pi;
   if(!api.setPose(&actual))resetExternalCameraLocked(false,false);
  }
  return; // pending native poses are heartbeat only; Visual does not apply them
 }
 if(status.owner!=L4D2VISUAL_CAMERA_OWNER_EXTERNAL||!status.camera_active||nativeHud.isOpen()){
  externalCameraActive=false;if(wasActive){externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cinematicTrackAt=0;cinematicBlockedSince=0;cameraActor.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicPathBlocked=false;externalCameraLastFrame=0;clearCinematicComposition();cinematicSampleAt=0;cinematicActorFresh=false;nextAfkIdlePoll=pollAt+1000;}
  if(!api.setPose(&actual))resetExternalCameraLocked(false,false);
  return;
 }
 nextAfkIdlePoll=0;
 AfkWorkSample work(frame.epoch,at);
 auto sample=readCinematicActor(frame,at);
 if(externalCameraLastFrame&&at-externalCameraLastFrame>500){externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cinematicTrackAt=0;cinematicBlockedSince=0;cameraActor.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicPathBlocked=false;}
 externalCameraLastFrame=at;
 const cinematic::Pose current{{actual.origin[0],actual.origin[1],actual.origin[2]},actual.angles[0],actual.angles[1],actual.angles[2]};
 if(!sample.ready){
  if(!cinematicMissingSince)cinematicMissingSince=at;
  if(at-cinematicMissingSince>=3000){note("Cinematic subject lost for 3s; native fallback");resetExternalCameraLocked(true,false);return;}
  // Observer target may be transiently absent during a bot takeover. The
  // actual detached pose remains owned by us; no stale coordinates or flight.
  externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cinematicTrackAt=0;cinematicBlockedSince=0;cameraActor.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicPathBlocked=false;clearCinematicComposition();
  if(!api.setPose(&actual)){resetExternalCameraLocked(false,false);return;}
  externalCameraActive=true;
  if(!cinematicLastMissingLog||at-cinematicLastMissingLog>=2000){cinematicLastMissingLog=at;note("AFK subject unavailable; holding external view");}
  return;
 }
 cinematicMissingSince=0;
 auto actor=cameraActor.update(sample,motionAt);
 if(externalDirector.planned&&(externalDirector.actorEpoch!=actor.epoch||externalDirector.actorHandle!=actor.handle)){externalDirector.reset();cinematicRecovery.reset();cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;recoveryGate.reset();cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicTrackAt=0;cinematicBlockedSince=0;cinematicPathBlocked=false;clearCinematicComposition(true);}
 // Compare final rendered view to the ABI view, independently of ownership.
 // If the engine overwrites later, report that rather than guessing new offsets.
 CameraPose rendered{};
 const bool renderedValid=cameraPose(frame,rendered);
 if(renderedValid&&(!cinematicLastViewMismatchLog||at-cinematicLastViewMismatchLog>=2000)){
  const float pitch=current.pitch*cinematic::pi/180.f,yaw=current.yaw*cinematic::pi/180.f;
  const Vec3 expected{std::cos(pitch)*std::cos(yaw),std::cos(pitch)*std::sin(yaw),-std::sin(pitch)};
  const float positionError=length(rendered.eye-current.eye);
  const float alignment=std::clamp(wall::dot(rendered.forward,expected),-1.f,1.f);
  if(positionError>4.f||alignment<std::cos(1.5f*cinematic::pi/180.f)){
   const float angleError=std::acos(alignment)*180.f/cinematic::pi;
   cinematicLastViewMismatchLog=at;note("AFK rendered/ABI pose mismatch distance="+std::to_string(positionError)+" angle="+std::to_string(angleError));
  }
 }
 if(!externalDirector.ready){if(!externalDirector.start(current)){resetExternalCameraLocked(true,false);return;}note("Cinematic acquired actual GetPose");}
 if(!externalCameraTraceProbed){externalCameraTraceProbed=true;externalCameraTrace=source_walls::resolveWorldTrace();if(!externalCameraTrace)note("Cinematic world trace unavailable; stationary fallback");}
 // The normal shot clock only starts after the initial short departure.
 if(!externalDirector.departureChecked){
  externalDirector.departureChecked=true;
  cinematicTraceBudget=112;
  if(externalDirector.departure.plan(motionAt,current,actor,cinematicPathClear))note("Cinematic initial model clearance started");
 }
 if(externalDirector.departure.active){
  const auto p=externalDirector.departure.step(motionAt);
  L4D2VisualCameraPoseV1 target{sizeof(target),{p.eye.x,p.eye.y,p.eye.z},{p.pitch,p.yaw,p.roll}};
  if(!api.setPose(&target)){resetExternalCameraLocked(false,false);return;}
  externalDirector.last=p;cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;cinematicTrackAt=motionAt;externalCameraActive=true;
  if(!externalDirector.departure.active)note("Cinematic initial model clearance completed");
  return;
 }
 const auto requested=cinematic::Style(std::clamp(config->cinematicStyle,0,5));
 const auto music=std::atomic_load(&snapshot);
 const auto song=music->at(static_cast<int64_t>(at));
 const auto lyricSong=song<0?song:song+(config->demo?0:config->offset);
 const unsigned mask=unsigned(config->cinematicMixedMask);
 const bool blockedReplan=cinematicBlockedSince&&at-cinematicBlockedSince>=700&&motionAt-externalDirector.begin>=1200;
 if(!cinematicRecovery.active&&(externalDirector.needsPlan(motionAt,actor,requested,mask)||(blockedReplan&&externalDirector.active!=cinematic::Style::Bird))){
  // Replan from the exact last rendered pose rather than an old target.
  externalDirector.last=current;
  clearCinematicComposition(true);
  const auto shotSequence=externalDirector.sequence;
  const auto shotStyle=cinematic::choose(requested,length(actor.velocity),shotSequence,true,mask);
  if(config->cinematicLyrics&&cinematic::surfaceStyle(shotStyle))cinematicPanels=findCinematicPanels(actor,current,shotStyle,at);
  unsigned span=config->cinematicLyrics&&music->playing?cinematic::duration(music->timeline,lyricSong,music->rate):6000;
  cinematicTraceBudget=336; // bounded per-shot world traces
  bool planned=false;
  if(shotStyle==cinematic::Style::Bird){
   if(externalDirector.active!=cinematic::Style::Bird||!externalDirector.planned){cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;}
   externalDirector.beginBird(motionAt,span,actor,requested,mask);planned=true;
  }else{
   cinematicBird.reset();cinematicBirdSample=0;cinematicBirdCombat=0;
   planned=externalDirector.plan(motionAt,span,actor,requested,cinematicPanels,cinematicPathClear,config->cinematicLyrics,mask);
  }
  if(!planned&&cinematicPanels.hasSecond){cinematicPanels.hasSecond=false;externalDirector.last=current;externalDirector.sequence=shotSequence;cinematicTraceBudget=112;planned=externalDirector.plan(motionAt,span,actor,requested,cinematicPanels,cinematicPathClear,config->cinematicLyrics,mask);}
  if(!planned&&cinematicPanels.ready){clearCinematicComposition(true);externalDirector.last=current;externalDirector.sequence=shotSequence;cinematicTraceBudget=112;planned=externalDirector.plan(motionAt,span,actor,requested,cinematicPanels,cinematicPathClear,config->cinematicLyrics,mask);}
  if(!planned||!cinematic::surfaceStyle(externalDirector.active))clearCinematicComposition(true);
  note("Cinematic shot style="+std::to_string(int(externalDirector.active))+" moving="+std::to_string(planned)+" actor="+std::to_string(actor.handle)+" requested="+std::to_string(int(shotStyle))+" panels="+std::to_string(cinematicPanels.ready)+" anticipate="+std::to_string(externalDirector.anticipating));
 }
 if(!config->cinematicLyrics)clearCinematicComposition();
 // Continuous world-space tracking, independent of artistic shot duration.
 const float dt=cinematicTrackAt&&motionAt>=cinematicTrackAt?std::min(.05f,float(motionAt-cinematicTrackAt)*.001f):0.f;cinematicTrackAt=motionAt;
 cinematic::Pose p=current;
 cinematicTraceBudget=280;
 const float range=externalDirector.active==cinematic::Style::Wide?1150.f:externalDirector.active==cinematic::Style::Bird?1000.f:850.f;
 auto action=cinematic::Recovery::Action::Normal;
 const bool birdMode=externalDirector.active==cinematic::Style::Bird;
 cinematic::BirdDecision birdDecision{};
 if(birdMode){
  source_native_queries::BatchScope nativeScope;
  if(!cinematicBirdSample||at-cinematicBirdSample>=200){
   cinematicBirdSample=at;
   auto sampleFrame=source_entities::captureCinematic(frame,actor.center);
   auto sight=[](Vec3 a,Vec3 b){trace::Result hit;return cinematicSightRay(a,b,hit)&&!hit.startSolid&&!hit.allSolid&&hit.fraction>=.999f;};
   cinematicBird.scene.sample(at,actor,sampleFrame,sight);
   if(cinematicBirdCombat!=cinematicBird.scene.combatHandle){cinematicBirdCombat=cinematicBird.scene.combatHandle;note(cinematicBirdCombat?"Bird combat focus selected":"Bird advance focus resumed");}
  }
  cinematicTraceBudget=280;
  unsigned sightBudget=384;
  auto sight=[&](Vec3 a,Vec3 b){if(!sightBudget)return false;--sightBudget;trace::Result hit;return cinematicSightRay(a,b,hit)&&!hit.startSolid&&!hit.allSolid&&hit.fraction>=.999f;};
  auto space=[&](Vec3 a){unsigned count=0;for(Vec3 offset:{Vec3{32,0,0},Vec3{-32,0,0},Vec3{0,32,0},Vec3{0,-32,0},Vec3{0,0,32}})if(sight(a,a+offset))++count;return float(count)/5.f;};
  birdDecision=cinematicBird.update(at,dt,current,actor,cinematic::birdLens(frame),cinematicPathBlocked,cinematicPathClear,sight,space);
  if(birdDecision.event)note(std::string("Bird ")+birdDecision.event+" distance="+std::to_string(length(current.eye-actor.center))+" target height="+std::to_string(birdDecision.pose.eye.z-actor.center.z)+" cap="+std::to_string(birdDecision.speedCap));
  if(birdDecision.native)action=cinematic::Recovery::Action::Native;else if(birdDecision.cut)action=cinematic::Recovery::Action::Cut;
 }else if(at>=cinematicRecovery.nextProbe){
  const bool visible=cinematicActorVisible(current.eye,actor);
  const bool healthy=recoveryGate.healthy(at,visible,length(current.eye-actor.center),range,cinematicRecovery.active);
  const bool wasRecovering=cinematicRecovery.active;
  action=cinematicRecovery.probe(at,current,actor,healthy,cinematicPathClear,cinematicActorVisible);
  if(!wasRecovering&&cinematicRecovery.active){note("Cinematic recovery: distance="+std::to_string(length(current.eye-actor.center))+" visible="+std::to_string(visible));clearCinematicComposition(true);}
  if(wasRecovering&&action==cinematic::Recovery::Action::Normal){externalDirector.rebase(current);clearCinematicComposition(true);note("Cinematic recovered; replanning");}
 }else if(cinematicRecovery.active)action=cinematicRecovery.hasTarget?cinematic::Recovery::Action::Follow:cinematic::Recovery::Action::Hold;
 if(action==cinematic::Recovery::Action::Native){note("Cinematic recovery exhausted; return to native and rearm");resetExternalCameraLocked(true,false);return;}
 if(action==cinematic::Recovery::Action::Cut){
  p=birdMode?birdDecision.pose:cinematic::look(cinematicRecovery.target,actor.center,current.yaw);
  // A cut does not traverse its intervening segment. Independently verify the
  // destination hull using direct TraceRay after the batch scope has ended.
  if(birdMode){cinematicTraceBudget=7;if(!cinematicPathClear(p.eye,p.eye)){p=current;cinematicBird.reset();cinematicBirdSample=0;note("Bird cut rejected by direct destination validation");}}
  if(birdMode)externalDirector.last=p;else externalDirector.rebase(p);cameraMotion.reset();cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;clearCinematicComposition(true);cinematicPathBlocked=false;cinematicBlockedSince=0;
  note("Cinematic camera cut: distance="+std::to_string(length(current.eye-actor.center)));
 }else{
  auto desired=birdMode?birdDecision.pose:action==cinematic::Recovery::Action::Normal?externalDirector.step(motionAt,actor):cinematicRecovery.desired(current,actor);
  p=cameraMotion.step(current,desired,dt,action!=cinematic::Recovery::Action::Normal&&length(desired.eye-current.eye)>220.f,action==cinematic::Recovery::Action::Normal&&externalDirector.anticipating,birdMode?birdDecision.speedCap:900.f,birdMode);
  if(action==cinematic::Recovery::Action::Hold||(birdMode&&!cinematicBird.moving&&cinematicPathBlocked)){p.eye=current.eye;cameraMotion.blocked();}
  cinematicTraceBudget=14;
  // Brake ahead of an obstruction; final short-segment validation is mandatory.
  if(length(p.eye-current.eye)>.001f&&length(cameraMotion.linear)>30.f){
   if(!cinematicLookaheadAt||at>=cinematicLookaheadAt+100){
    cinematicLookaheadAt=at;
    auto ahead=p.eye+cinematic::limited(cameraMotion.linear*.12f,64.f);
    cinematicLookaheadBlocked=!cinematicPathClear(current.eye,ahead);
   }
   if(cinematicLookaheadBlocked){p.eye=cinematic::mix(current.eye,p.eye,.35f);cameraMotion.linear=cameraMotion.linear*.7f;}
  }else{cinematicLookaheadAt=0;cinematicLookaheadBlocked=false;}
  cinematicPathBlocked=length(p.eye-current.eye)>.001f&&!cinematicPathClear(current.eye,p.eye);
  if(cinematicPathBlocked){p.eye=current.eye;cameraMotion.blocked();if(!cinematicBlockedSince)cinematicBlockedSince=at;}
  else cinematicBlockedSince=0;
  externalDirector.last=p;
 }
 const Vec3 panelEye=renderedValid?rendered.eye:current.eye;
 auto panelStyle=cinematicRecovery.active?cinematic::Style::Orbit:externalDirector.active;
 if(config->cinematicLyrics){
  if(cinematicGroundKey!=music->key||cinematicGroundGeneration!=music->generation||cinematicGroundEpoch!=actor.epoch){cinematicGround.reset();cinematicGroundKey=music->key;cinematicGroundGeneration=music->generation;cinematicGroundEpoch=actor.epoch;}
  const int groundIndex=lyricSong<0?-1:indexAt(music->timeline,lyricSong);
  cinematicGround.update(groundIndex,at,unsigned(std::max(0,config->lingerMs)+std::max(0,config->transition)),panelStyle==cinematic::Style::Bird,[&](wall::Panel& panel){
   return cinematic::findGround(actor,panelEye,cinematicRay,[&](const wall::Panel& candidate){return wallscene::onScreen(candidate,frame,float(frame.width),float(frame.height));},panel);
  });
  cinematicGround.refresh(at,panelEye,cinematicSightRay);
 }
 if(config->cinematicLyrics&&panelStyle!=cinematic::Style::Mixed&&(cinematicRecovery.active||!cinematic::surfaceStyle(externalDirector.active)||!cinematicPanels.ready)){
  if(!cinematicDynamicPanel){cinematicPanels={};cinematicPanels.epoch=actor.epoch;cinematicPanels.serial=++cinematicSerial;cinematicPanels.ready=true;cinematicDynamicPanel=true;}
  if(panelStyle!=cinematic::Style::Bird)cinematicPanels.first=cinematic::freePanel(panelStyle,actor,panelEye);
  cinematicPanels.hasSecond=panelStyle==cinematic::Style::Wide;
  if(cinematicPanels.hasSecond)cinematicPanels.second=cinematic::freePanel(panelStyle,actor,panelEye,true);
 }
 L4D2VisualCameraPoseV1 target{sizeof(target),{p.eye.x,p.eye.y,p.eye.z},{p.pitch,p.yaw,p.roll}};
 if(!api.setPose(&target)){resetExternalCameraLocked(false,false);return;}
 externalCameraActive=true;
 // Publish geometry each Source frame; trace visibility at 10 Hz only.
 // A new composition needs its own initial visibility sample.
 if(cinematicPanels.ready||!cinematicGround.anchors.empty()){
  CinematicLyricShot shot;auto prior=std::atomic_load(&cinematicLyricShot);
  shot.panels=cinematicPanels;shot.panels.tick=at;shot.dynamic=cinematicDynamicPanel;shot.actor=sample;shot.style=panelStyle;
  shot.key=music->key;shot.generation=music->generation;shot.ground=cinematicGround.anchors;
  const bool same=prior->panels.serial==shot.panels.serial&&prior->key==shot.key&&prior->generation==shot.generation;
  shot.index=same?prior->index:std::max(0,indexAt(music->timeline,lyricSong));
  const bool sameGeometry=prior->panels.serial==shot.panels.serial&&prior->dynamic==shot.dynamic&&(!shot.dynamic||prior->style==shot.style);
  if(!sameGeometry||at>=cinematicVisibilityAt){
   cinematicVisibilityAt=at+100;shot.visibilityTick=at;
   shot.firstVisible=panelStyle!=cinematic::Style::Bird&&trace::visible(shot.panels.first,panelEye,cinematicSightRay);
   shot.secondVisible=shot.panels.hasSecond&&trace::visible(shot.panels.second,panelEye,cinematicSightRay);
  }else{shot.visibilityTick=prior->visibilityTick;shot.firstVisible=prior->firstVisible;shot.secondVisible=prior->secondVisible;}
  std::atomic_store(&cinematicLyricShot,std::make_shared<const CinematicLyricShot>(std::move(shot)));
 }
}
void captureSourceFeatures(const GameCameraFrame& frame){
 lifetime::Guard guard;if(!guard)return;
 const auto demand=source_camera::captureState.load()==6?sourceDemand():frameDemand;
 source_entities::cinematicRequested=demand.cinematic;source_roster::enabled=demand.roster;source_roster::capture(frame);
 auto config=std::atomic_load(&settings);const bool automatic=demand.automatic;source_entities::autoRequested=automatic;
 CameraPose view;static std::shared_ptr<const Config> previousConfig;static uint64_t previousTick=0;static uint32_t previousEpoch=0;static inventory::FollowRequest cached;
 if(!automatic){cached={};previousConfig.reset();}else if(cameraPose(frame,view)){auto inventory=std::atomic_load(&source_entities::snapshot);if(previousConfig!=config||previousTick!=inventory->tick||previousEpoch!=frame.epoch){cached=autoSelector.choose(*inventory,config->autoFollow,view,frame.epoch,frame.tick);previousConfig=config;previousTick=inventory->tick;previousEpoch=frame.epoch;}if(frame.tick<inventory->tick||frame.tick-inventory->tick>600)cached={};}
 inventory::FollowRequest request=cached;
 auto old=std::atomic_load(&source_entities::automaticRequest);if(old->enabled!=request.enabled||old->handle!=request.handle||old->epoch!=request.epoch){std::atomic_store(&source_entities::automaticRequest,std::make_shared<const inventory::FollowRequest>(request));if(!request.enabled){source_entities::nextAutomatic=0;std::atomic_store(&source_entities::automaticSnapshot,std::make_shared<const inventory::Frame>());}}
 if(demand.wall||(!frame.active&&source_camera::captureState.load()==6))source_walls::onFrame(frame);source_entities::onFrame(frame,demand.manual);try{tickExternalCameraTest(frame);}catch(...){std::lock_guard<std::mutex> lock(externalCameraMutex);resetExternalCameraLocked(true,false);note("AFK camera suspended after a planning exception; feature remains enabled");}
}
void shutdownFromEngine();
class LyricsPlugin final:public IL4NPlugin {
 bool started=false,attempted=false,duplicate=false;std::atomic<bool> stopStarted{false};HANDLE renderOwner=nullptr;
public:
 const char* GetName()override{return "L4D2DangoMusic";}
 const char* GetVersion()override{return "1.2.3-rc1";}
 const char* RequestHudMenu(bool title)override{lifetime::Guard guard;if(!guard)return nullptr;start();if(duplicate){if(title)return u8"L4D2DangoMusic 1.2.3-rc1 · 重复副本已阻止";return page(u8"重复副本未启用绘制",item(u8"查看实际 DLL 路径与其他模块",24));}if(title)return "L4D2DangoMusic 1.2.3-rc1";nativeHud.open();return nativeEntryMenu();}
 void start(){if(attempted||lifetime::closing.load())return;attempted=true;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<const wchar_t*>(&fileLog),&ownModule);wchar_t path[32768]{};if(!GetModuleFileNameW(ownModule,path,32768))return;ownPath=path;pluginDirectory=ownPath.parent_path();logger=fileLog;nativeHud.configure(buildNativeMenu,activateNativeMenu,closeNativeMenu,nativeMenuNotice,note,updateHudAppearance);
 std::wstring ownerName=L"Local\\L4D2DangoMusic-render-"+std::to_wstring(GetCurrentProcessId());SetLastError(ERROR_SUCCESS);renderOwner=CreateMutexW(nullptr,FALSE,ownerName.c_str());DWORD ownerError=GetLastError();
 if(!renderOwner||ownerError==ERROR_ALREADY_EXISTS){duplicate=true;if(renderOwner)CloseHandle(renderOwner);renderOwner=nullptr;note("Duplicate renderer blocked pid="+std::to_string(GetCurrentProcessId())+" dll="+ownPath.u8string());return;}
 HMODULE pinned=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&fileLog),&pinned)){CloseHandle(renderOwner);renderOwner=nullptr;note("DLL lifetime pin failed");return;}
 note("Runtime pid="+std::to_string(GetCurrentProcessId())+" dll="+ownPath.u8string());
 note("Build flavor: v1.2.3-rc1 ABCD active");
 note("WorldFollow v1.2.3-rc1: main-scene rendering with existing glyph atlas; compatibility fallback enabled");
#if DANGO_DIAGNOSTICS
 for(auto& other:relatedModules())note("Other lyric module: "+other);
#endif
 started=load(pluginDirectory);if(!started){CloseHandle(renderOwner);renderOwner=nullptr;}source_camera::logger=note;if(started){source_camera::frameListener=captureSourceFeatures;source_camera::captureDemand=cameraCaptureNeeded;source_camera::shutdownListener=shutdownFromEngine;source_scene::stageConsumer.store(&drawF7Stage,std::memory_order_release);}}
 void OnModuleLoaded(const char* name,std::uintptr_t handle)override{lifetime::Guard guard;if(!guard)return;start();if(!started||!name)return;std::string n(name);const bool client=n=="client"||n=="client.dll",engine=n=="engine"||n=="engine.dll";if(!client&&!engine)return;if(client)source_camera::clientModule=reinterpret_cast<HMODULE>(handle);if(engine)source_camera::engineModule=reinterpret_cast<HMODULE>(handle);source_camera::connect();source_scene::connect();}
 void OnGameLaunch()override{lifetime::Guard guard;if(!guard)return;start();if(!started)return;if(!source_camera::clientModule)source_camera::clientModule=GetModuleHandleW(L"client.dll");if(!source_camera::engineModule)source_camera::engineModule=GetModuleHandleW(L"engine.dll");source_camera::connect();source_scene::connect();}
 void OnD3DDeviceCreated(void* pointer,bool)override{lifetime::Guard guard;if(!guard)return;start();if(!started||!pointer)return;
 const l4npresent::Client client{sizeof(l4npresent::Client),l4npresent::Version,l4npresent::Dango,nullptr,&presentEnter,&presentLeave,&presentPrepare,&presentDraw,&presentFinish,&presentCreated,&presentBeforeReset,&presentAfterReset};
 auto hr=presentEndpoint.connect(client,static_cast<IDirect3DDevice9*>(pointer));
 if(SUCCEEDED(hr))note(presentEndpoint.host?"Present Broker V1: HOST DangoMusic":"Present Broker V1: CLIENT DangoMusic");
 else note("Present Broker V1: DangoMusic attach failed, no competing hook installed");}
 // L4N's destructor path may be under Loader Lock. No waits, locks,
 // resource releases, cross-DLL calls, or worker destruction here.
 void requestStop() noexcept {lifetime::requestStop();source_scene::stageConsumer.store(nullptr,std::memory_order_release);source_scene::wanted=false;stopping=true;externalCameraTest=false;externalCameraActive=false;source_camera::frameListener=nullptr;}
 // Normal Source Shutdown / explicit export, outside Loader Lock.
 void stop(){
  requestStop();if(stopStarted.exchange(true))return;wake.notify_all();
  if(worker){if(WaitForSingleObject(worker,2500)!=WAIT_OBJECT_0){note("DangoMusic shutdown deferred: worker not stopped; module retained");stopStarted=false;return;}CloseHandle(worker);worker=nullptr;}
  const auto deadline=GetTickCount64()+1000;
  while(lifetime::callbacks.load()&&GetTickCount64()<deadline)Sleep(1);
  if(lifetime::callbacks.load()){note("DangoMusic shutdown deferred: callbacks in flight; module retained");stopStarted=false;return;}
  if(!disconnectPresent()){note("DangoMusic shutdown deferred: Present Broker transaction active");stopStarted=false;return;}
  stopExternalCameraTest();source_camera::shutdownListener=nullptr;source_scene::stop();source_camera::stop();if(started){shutdown();started=false;}
  if(renderOwner){CloseHandle(renderOwner);renderOwner=nullptr;}
  note("DangoMusic shutdown complete");
 }
 ~LyricsPlugin()override{requestStop();}
};
}
LyricsPlugin& instance(){static LyricsPlugin* plugin=new LyricsPlugin;return *plugin;}
namespace { void shutdownFromEngine(){instance().stop();} }
#if defined(__GNUC__) && !defined(_MSC_VER)
// L4N is an MSVC C++ interface. GNU's two destructor vtable entries are NOT
// compatible. Export an explicit MSVC x86 table; delegate into the native object.
namespace {
void* __fastcall abiDestructor(void* self,void*,unsigned){instance().requestStop();return self;}
unsigned __fastcall abiVersion(void*,void*){return 2;}
const char* __fastcall abiName(void*,void*){return instance().GetName();}
const char* __fastcall abiRelease(void*,void*){return instance().GetVersion();}
void __fastcall abiModule(void*,void*,const char* name,uintptr_t handle){instance().OnModuleLoaded(name,handle);}
void __fastcall abiLaunch(void*,void*){instance().OnGameLaunch();}
void __fastcall abiD3D(void*,void*,void*){}
void __fastcall abiDevice(void*,void*,void* device,bool dxvk){instance().OnD3DDeviceCreated(device,dxvk);}
const char* __fastcall abiMenu(void*,void*,bool title){return instance().RequestHudMenu(title);}
void* msvcVtable[]={reinterpret_cast<void*>(&abiDestructor),reinterpret_cast<void*>(&abiVersion),reinterpret_cast<void*>(&abiName),reinterpret_cast<void*>(&abiRelease),reinterpret_cast<void*>(&abiModule),reinterpret_cast<void*>(&abiLaunch),reinterpret_cast<void*>(&abiD3D),reinterpret_cast<void*>(&abiDevice),reinterpret_cast<void*>(&abiMenu)};
struct MsvcObject{void** table;};MsvcObject msvcObject{msvcVtable};
}
extern "C" __declspec(dllexport) IL4NPlugin* GetL4NPluginInstance(){return reinterpret_cast<IL4NPlugin*>(&msvcObject);}
#else
extern "C" __declspec(dllexport) IL4NPlugin* GetL4NPluginInstance(){return &instance();}
#endif
extern "C" __declspec(dllexport) void L4D2DangoMusicShutdown(){instance().stop();}
