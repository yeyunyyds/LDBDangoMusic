#pragma once
// Verified Source main-scene capture + optional F7 world-lyric dispatch.
// The hook only reads scene matrices/surface identity and invokes a consumer.
// It never creates Source materials, textures, meshes or native triangles.
#include "source_camera.hpp"
#include "source_scene_policy.hpp"
#include "plugin_lifetime.hpp"
#if defined(DANGO_LDGF_F7_RESEARCH)
#include "ldgf_f7_bridge.hpp"
#endif
#include <d3d9.h>
#include <mutex>
#include <cstring>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
namespace dango::source_scene {
using namespace source_camera;
// All addresses are from the same checked x86 binary as F7.
inline constexpr uintptr_t viewTables[]={0x58ca74,0x5a45cc,0x5c142c};
inline constexpr unsigned slot=34;
inline constexpr uintptr_t originalRva=0x1cb870,callRva=0x1d73e5,returnRva=0x1d73f2;
inline constexpr uintptr_t renderGlobalRva=0x735e48,renderObjectRva=0x428f6c,renderTableRva=0x3778dc,matrixRva=0x1161a0;
inline constexpr unsigned matrixSlot=53;
using Stage=void(__thiscall*)(void*,const void*);
using MatrixFn=void(__thiscall*)(void*,const void*,Matrix4*,Matrix4*,Matrix4*,Matrix4*);
using SizeFn=void(__thiscall*)(void*,int&,int&);
using BoolFn=bool(__thiscall*)(void*);
inline std::mutex mutex;
inline Stage original=nullptr;
inline std::atomic<bool> installed{false},wanted{false};
inline std::atomic<IDirect3DDevice9*> boundDevice{nullptr};
inline std::atomic<DWORD> boundThread{0};
// Matrix capture and D3D surface provenance are independent observations.
// F7 may provide an entirely valid Source matrix even when the current D3D
// render target cannot be read. Never use that matrix for depth drawing
// without the second proof, but retain it for explicit diagnosis.
inline std::atomic<uint64_t> captures{0},failures{0},consumed{0},misses{0},surfaceMisses{0};
inline std::atomic<uint64_t> surfaceCaptures{0},surfaceProbeMisses{0};
inline std::atomic<uint64_t> noStage{0},cameraMismatch{0};
inline std::atomic<uint64_t> unboundSurface{0},deviceMismatch{0},rtMismatch{0},dsMismatch{0};
inline std::atomic<uint64_t> depthRangeMismatch{0};
// If an A2V viewport switch happens BEFORE the Source stage capture, the
// supposed F7-first handoff cannot succeed for that render invocation.
inline std::atomic<uint64_t> primaryViews{0},secondaryViews{0},a2vBeforeStage{0},stageAfterA2v{0};
inline std::atomic<uint64_t> planningReuses{0};
// F7 single-stage submission: hand the authentic main-scene frame
// straight to the existing glyph renderer while PostViewDrawScene is active.
// No Source material/texture creation, no additional native engine hooks.
using StageConsumer=bool (*)(IDirect3DDevice9*,const GameCameraFrame&) noexcept;
inline std::atomic<StageConsumer> stageConsumer{nullptr};
inline std::atomic<uint64_t> stageConsumerCalls{0},stageConsumerDrawn{0},stageConsumerDeclined{0};
inline std::atomic<uint64_t> duplicateStagesSkipped{0};
inline thread_local uint64_t drawnSerial=0;
inline thread_local uint64_t earlyLookupSerial=0;
struct Capture {
 GameCameraFrame frame{};
 source_scene_policy::SurfaceIdentity surfaces{};
 uint64_t serial=0;
 DWORD thread=0;
 bool ready=false;
};
inline thread_local Capture latest{};
inline void bindDevice(IDirect3DDevice9* device){
 boundThread.store(device?GetCurrentThreadId():0,std::memory_order_release);
 boundDevice.store(device,std::memory_order_release);
}
// Probe the current COM identities, then release every reference before
// returning. Never hold a D3D resource across Present, Reset, or shutdown.
inline bool surfaces(IDirect3DDevice9* d,unsigned width,unsigned height,
                     source_scene_policy::SurfaceIdentity& out){
 if(!d)return false;
 IDirect3DSurface9* rt=nullptr;IDirect3DSurface9* ds=nullptr;
 IUnknown* xr=nullptr;IUnknown* xd=nullptr;
 struct ReleaseAll {
  IDirect3DSurface9*& rt;IDirect3DSurface9*& ds;
  IUnknown*& xr;IUnknown*& xd;
  ~ReleaseAll(){if(xd)xd->Release();if(xr)xr->Release();
                 if(ds)ds->Release();if(rt)rt->Release();}
 } cleanup{rt,ds,xr,xd};
 D3DVIEWPORT9 vp{};D3DSURFACE_DESC color{},depth{};
 if(FAILED(d->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=width||vp.Height!=height)return false;
 // Even identical RT/DS COM objects do not establish equivalent depth
 // values if the viewport depth range differs at F7 and A2V boundaries.
 if(!std::isfinite(vp.MinZ)||!std::isfinite(vp.MaxZ)||
    std::abs(vp.MinZ)>.0001f||std::abs(vp.MaxZ-1.f)>.0001f){
  ++depthRangeMismatch;return false;
 }
 if(FAILED(d->GetRenderTarget(0,&rt))||!rt||
    FAILED(d->GetDepthStencilSurface(&ds))||!ds||
    FAILED(rt->GetDesc(&color))||FAILED(ds->GetDesc(&depth))||
    color.Width!=width||color.Height!=height||
    depth.Width!=width||depth.Height!=height||
    color.MultiSampleType!=depth.MultiSampleType||
    color.MultiSampleQuality!=depth.MultiSampleQuality||
    FAILED(rt->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&xr)))||!xr||
    FAILED(ds->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&xd)))||!xd)return false;
 out={reinterpret_cast<uintptr_t>(d),
      reinterpret_cast<uintptr_t>(xr),reinterpret_cast<uintptr_t>(xd)};
 return out.valid();
}
inline bool checkBytes(uintptr_t p,const unsigned char* bytes,size_t count){
 return readable(reinterpret_cast<void*>(p),count)&&!std::memcmp(reinterpret_cast<void*>(p),bytes,count);
}
inline bool swap(void** target,void* expected,void* replacement){
 DWORD old=0;if(!VirtualProtect(target,sizeof(void*),PAGE_READWRITE,&old))return false;
 void* actual=InterlockedCompareExchangePointer(target,replacement,expected);
 DWORD ignored=0;VirtualProtect(target,sizeof(void*),old,&ignored);return actual==expected;
}
inline void* global(uintptr_t p){
 auto addr=reinterpret_cast<void**>(p);return readable(addr,sizeof(void*))?*addr:nullptr;
}
inline bool renderReady(uintptr_t clientBase,uintptr_t engineBase,void*& render){
 render=global(clientBase+renderGlobalRva);
 if(reinterpret_cast<uintptr_t>(render)!=engineBase+renderObjectRva||!readable(render,sizeof(void*)))return false;
 auto vt=*reinterpret_cast<void***>(render);
 return reinterpret_cast<uintptr_t>(vt)==engineBase+renderTableRva&&
        readable(vt,(matrixSlot+1)*sizeof(void*))&&
        reinterpret_cast<uintptr_t>(vt[matrixSlot])==engineBase+matrixRva&&
        executable(vt[matrixSlot]);
}
inline void __fastcall capture(void* self,void*,const void* view){
#if defined(_MSC_VER)
 auto returnAddress=reinterpret_cast<uintptr_t>(_ReturnAddress());
#else
 auto returnAddress=reinterpret_cast<uintptr_t>(__builtin_return_address(0));
#endif
 // Original Source callback always executes, even while plugin shutdown
 // refuses new work. Guard its in-flight lifetime before any plugin state.
 lifetime::Guard lease;
 if(original)original(self,view);
 if(!lease||!installed.load(std::memory_order_acquire)||
    !wanted.load(std::memory_order_relaxed)||!hooked||renderScope!=1)return;
 const auto clientBase=reinterpret_cast<uintptr_t>(clientModule),engineBase=reinterpret_cast<uintptr_t>(engineModule);
 if(returnAddress!=clientBase+returnRva)return;
 // Do not invalidate the last main-scene snapshot for unrelated
 // post-view subpasses. A secondary view can run after the main pass in
 // the same View_Render invocation (reflections, viewmodels, portals).
 try{
  if(!readable(view,0xd0)||!readable(engine,sizeof(void*)))return;
  const auto b=static_cast<const unsigned char*>(view);int x=0,y=0,w=0,h=0,sw=0,sh=0;
  std::memcpy(&x,b,4);std::memcpy(&y,b+8,4);std::memcpy(&w,b+16,4);std::memcpy(&h,b+24,4);
  auto vt=*reinterpret_cast<void***>(engine);
  if(!readable(vt,(LoadingSlot+1)*sizeof(void*))||
     !reinterpret_cast<BoolFn>(vt[InGameSlot])(engine)||
     reinterpret_cast<BoolFn>(vt[LoadingSlot])(engine))return;
  reinterpret_cast<SizeFn>(vt[ScreenSizeSlot])(engine,sw,sh);
  if(!source_scene_policy::primaryViewport(x,y,w,h,sw,sh)){
   ++secondaryViews;return;
  }
  ++primaryViews;
  if(earlyLookupSerial==renderSerial)++stageAfterA2v;
  // Only a NEW PRIMARY view is allowed to replace or invalidate a primary
  // capture. If its camera probe fails, fail closed rather than reuse an
  // earlier primary capture from the same render invocation.
  latest.ready=false;
  void* render=nullptr;
  if(!renderReady(clientBase,engineBase,render)){++failures;return;}
  GameCameraFrame f{};f.active=1;f.epoch=epoch;f.width=unsigned(w);f.height=unsigned(h);f.tick=GetTickCount64();
  Matrix4 projection{},pixels{};
  reinterpret_cast<MatrixFn>(engineBase+matrixRva)(render,view,&f.worldToView,&projection,&f.worldToClip,&pixels);
  CameraPose pose{};
  if(!usableCamera(f,f.tick,pose)){++failures;return;}
  Capture next{f,{},renderSerial,GetCurrentThreadId(),true};
  // Record the F7-confirmed matrix regardless of D3D surface availability.
  // A missing or differently bound framebuffer must still fail closed in get().
  auto d=boundDevice.load(std::memory_order_acquire);
  if(d&&GetCurrentThreadId()==boundThread.load(std::memory_order_acquire)){
   source_scene_policy::SurfaceIdentity key{};
   if(surfaces(d,unsigned(w),unsigned(h),key)){
    next.surfaces=key;++surfaceCaptures;
   }else{++surfaceProbeMisses;}
  }else{++surfaceProbeMisses;}
  latest=next;++captures;
#if defined(DANGO_LDGF_F7_RESEARCH)
  // Existing verified post-scene callback, immediately after the original.
  // This is an opt-in transport observation, not a GPU depth export.
  // Keep the original world lyrics behavior even if Bridge is unavailable.
  if(next.surfaces.valid())
   (void)ldgf_f7::publish(d,f.epoch,f.width,f.height,renderSerial);
#endif
  // Only a same-thread full-screen main view with a valid D3D framebuffer
  // may attempt direct stage drawing. The consumer must own state restoration.
  if(next.surfaces.valid()){
   auto consumer=stageConsumer.load(std::memory_order_acquire);
   if(consumer&&drawnSerial==renderSerial){++duplicateStagesSkipped;}
   else if(consumer){
    ++stageConsumerCalls;
    if(consumer(d,f)){drawnSerial=renderSerial;++stageConsumerDrawn;}
    else ++stageConsumerDeclined;
   }
  }
 }catch(...){++failures;}
}
// Present-time lyric-layout planning may use the most recent verified F7
// MAIN camera if VEngineClient's snapshot failed. This does NOT authorize a
// D3D depth draw: get() still rechecks the live render serial and RT/DS.
inline bool planningFrame(GameCameraFrame& out,uint32_t expectedEpoch,
                          unsigned width,unsigned height,uint64_t now){
 if(!installed.load(std::memory_order_acquire)||!wanted.load(std::memory_order_relaxed)||
    !latest.ready||latest.thread!=GetCurrentThreadId()||
    latest.serial!=renderSerial||
    !source_scene_policy::stageMatchesRender(latest.frame,expectedEpoch,
                                             width,height,now))return false;
 out=latest.frame;++planningReuses;return true;
}
inline bool get(IDirect3DDevice9* device,uintptr_t rt,uintptr_t ds,
                uint32_t expectedEpoch,unsigned expectedWidth,unsigned expectedHeight,
                GameCameraFrame& out,uint64_t now){
 if(!installed.load(std::memory_order_acquire)||!hooked||renderScope!=1||
    !latest.ready||latest.serial!=renderSerial||
    latest.thread!=GetCurrentThreadId()){
  if(installed.load(std::memory_order_relaxed)&&hooked&&renderScope==1&&
     earlyLookupSerial!=renderSerial){
   earlyLookupSerial=renderSerial;++a2vBeforeStage;
  }
  ++misses;++noStage;return false;
 }
 if(!source_scene_policy::stageMatchesRender(latest.frame,expectedEpoch,
                                             expectedWidth,expectedHeight,now)){
  ++misses;++cameraMismatch;return false;
 }
 const source_scene_policy::SurfaceIdentity drawing{
  reinterpret_cast<uintptr_t>(device),rt,ds
 };
 const auto match=source_scene_policy::classifySurfaces(latest.surfaces,drawing);
 if(match!=source_scene_policy::SurfaceMatch::Match){
  ++misses;++surfaceMisses;
  switch(match){
   case source_scene_policy::SurfaceMatch::Missing:++unboundSurface;break;
   case source_scene_policy::SurfaceMatch::Device:++deviceMismatch;break;
   case source_scene_policy::SurfaceMatch::RenderTarget:++rtMismatch;break;
   case source_scene_policy::SurfaceMatch::DepthStencil:++dsMismatch;break;
   case source_scene_policy::SurfaceMatch::Match:break;
  }
  return false;
 }
 out=latest.frame;++consumed;return true;
}
inline bool connect(){
 std::lock_guard<std::mutex> lock(mutex);
 if(installed.load(std::memory_order_acquire))return true;
 if(!hooked||!clientModule||!engineModule)return false;
 const auto c=reinterpret_cast<uintptr_t>(clientModule),e=reinterpret_cast<uintptr_t>(engineModule);
 const unsigned char callsite[]={0x8b,0x03,0x8b,0x90,0x88,0,0,0,0x57,0x8b,0xcb,0xff,0xd2};
 const unsigned char entry[]={0xc2,0x04,0x00};
 const unsigned char matrix[]={0x55,0x8b,0xec,0x8b,0x45,0x10,0x8b,0x4d,0x0c};
 if(!checkBytes(c+callRva,callsite,sizeof(callsite))||
    !checkBytes(c+originalRva,entry,sizeof(entry))||
    !checkBytes(e+matrixRva,matrix,sizeof(matrix))){
  log("SourceScene main-scene capture refused: binary fingerprint mismatch");return false;
 }
 // Source's render singleton can be initialized after OnGameLaunch.
 // The original F7 path verifies this object inside each scene callback.
 // Do not refuse hook installation just because startup is still early.
 const auto expected=reinterpret_cast<void*>(c+originalRva);
 for(auto rva:viewTables){
  auto vt=reinterpret_cast<void**>(c+rva);
  if(!readable(vt,(slot+1)*sizeof(void*))||vt[slot]!=expected){
   log("SourceScene main-scene capture refused: CViewRender vtable differs");return false;
  }
 }
 original=reinterpret_cast<Stage>(expected);
 unsigned done=0;
 for(auto rva:viewTables){
  if(!swap(reinterpret_cast<void**>(c+rva)+slot,expected,reinterpret_cast<void*>(&capture))){
   for(unsigned i=0;i<done;++i)swap(reinterpret_cast<void**>(c+viewTables[i])+slot,
                                  reinterpret_cast<void*>(&capture),expected);
   log("SourceScene main-scene capture refused: stage hook installation failed");
   return false;
  }++done;
 }
 installed.store(true,std::memory_order_release);
 log("SourceScene: main-scene lyric stage ready (verified PostViewDrawScene[34] 3/3)");
 return true;
}
inline void stop(){
 std::lock_guard<std::mutex> lock(mutex);
 if(installed.load(std::memory_order_acquire)&&clientModule){
  auto c=reinterpret_cast<uintptr_t>(clientModule);
  for(auto rva:viewTables){
   auto p=reinterpret_cast<void**>(c+rva)+slot;
   if(readable(p,sizeof(void*)))swap(p,reinterpret_cast<void*>(&capture),reinterpret_cast<void*>(original));
  }
 }
 stageConsumer.store(nullptr,std::memory_order_release);
 installed.store(false,std::memory_order_release);wanted=false;bindDevice(nullptr);latest={};drawnSerial=0;
}
}
