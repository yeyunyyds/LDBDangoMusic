#pragma once
// Minimal F7-derived Source scene MATRIX CAPTURE ONLY.
// Does not create materials, textures, meshes, or draw native triangles.
#include "source_camera.hpp"
#include "source_scene_policy.hpp"
#include "plugin_lifetime.hpp"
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
inline bool installed=false;
inline std::atomic<bool> wanted{false};
inline std::atomic<uint64_t> captures{0},failures{0},consumed{0},misses{0};
struct Capture {GameCameraFrame frame{};uint64_t serial=0;DWORD thread=0;bool ready=false;};
inline thread_local Capture latest{};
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
 if(!lease||!installed||!wanted.load(std::memory_order_relaxed)||!hooked||renderScope!=1)return;
 const auto clientBase=reinterpret_cast<uintptr_t>(clientModule),engineBase=reinterpret_cast<uintptr_t>(engineModule);
 if(returnAddress!=clientBase+returnRva)return;
 try{
  if(!readable(view,0xd0)||!readable(engine,sizeof(void*)))return;
  const auto b=static_cast<const unsigned char*>(view);int x=0,y=0,w=0,h=0,sw=0,sh=0;
  std::memcpy(&x,b,4);std::memcpy(&y,b+8,4);std::memcpy(&w,b+16,4);std::memcpy(&h,b+24,4);
  auto vt=*reinterpret_cast<void***>(engine);
  if(!readable(vt,(LoadingSlot+1)*sizeof(void*))||
     !reinterpret_cast<BoolFn>(vt[InGameSlot])(engine)||
     reinterpret_cast<BoolFn>(vt[LoadingSlot])(engine))return;
  reinterpret_cast<SizeFn>(vt[ScreenSizeSlot])(engine,sw,sh);
  if(x||y||w<64||h<64||w!=sw||h!=sh)return;
  void* render=nullptr;
  if(!renderReady(clientBase,engineBase,render)){++failures;return;}
  GameCameraFrame f{};f.active=1;f.epoch=epoch;f.width=unsigned(w);f.height=unsigned(h);f.tick=GetTickCount64();
  Matrix4 projection{},pixels{};
  reinterpret_cast<MatrixFn>(engineBase+matrixRva)(render,view,&f.worldToView,&projection,&f.worldToClip,&pixels);
  CameraPose pose{};
  if(!usableCamera(f,f.tick,pose)){++failures;return;}
  latest={f,renderSerial,GetCurrentThreadId(),true};
  ++captures;
 }catch(...){++failures;}
}
inline bool get(const GameCameraFrame& current,GameCameraFrame& out,uint64_t now){
 if(!installed||!hooked||renderScope!=1||!latest.ready||
    latest.serial!=renderSerial||latest.thread!=GetCurrentThreadId()||
    !source_scene_policy::matches(latest.frame,current,now)){
  ++misses;return false;
 }
 out=latest.frame;++consumed;return true;
}
inline bool connect(){
 std::lock_guard<std::mutex> lock(mutex);
 if(installed)return true;
 if(!hooked||!clientModule||!engineModule)return false;
 const auto c=reinterpret_cast<uintptr_t>(clientModule),e=reinterpret_cast<uintptr_t>(engineModule);
 const unsigned char callsite[]={0x8b,0x03,0x8b,0x90,0x88,0,0,0,0x57,0x8b,0xcb,0xff,0xd2};
 const unsigned char entry[]={0xc2,0x04,0x00};
 const unsigned char matrix[]={0x55,0x8b,0xec,0x8b,0x45,0x10,0x8b,0x4d,0x0c};
 if(!checkBytes(c+callRva,callsite,sizeof(callsite))||
    !checkBytes(c+originalRva,entry,sizeof(entry))||
    !checkBytes(e+matrixRva,matrix,sizeof(matrix))){
  log("SourceScene F7 matrix capture refused: binary fingerprint mismatch");return false;
 }
 // Source's render singleton can be initialized after OnGameLaunch.
 // The original F7 path verifies this object inside each scene callback.
 // Do not refuse hook installation just because startup is still early.
 const auto expected=reinterpret_cast<void*>(c+originalRva);
 for(auto rva:viewTables){
  auto vt=reinterpret_cast<void**>(c+rva);
  if(!readable(vt,(slot+1)*sizeof(void*))||vt[slot]!=expected){
   log("SourceScene F7 matrix capture refused: CViewRender vtable differs");return false;
  }
 }
 original=reinterpret_cast<Stage>(expected);
 unsigned done=0;
 for(auto rva:viewTables){
  if(!swap(reinterpret_cast<void**>(c+rva)+slot,expected,reinterpret_cast<void*>(&capture))){
   for(unsigned i=0;i<done;++i)swap(reinterpret_cast<void**>(c+viewTables[i])+slot,
                                  reinterpret_cast<void*>(&capture),expected);
   log("SourceScene F7 matrix capture refused: stage hook installation failed");
   return false;
  }++done;
 }
 installed=true;
 log("SourceScene F7 MATRIX: verified PostViewDrawScene[34] 3/3 tables; no native material or triangle hooks");
 return true;
}
inline void stop(){
 std::lock_guard<std::mutex> lock(mutex);
 if(installed&&clientModule){
  auto c=reinterpret_cast<uintptr_t>(clientModule);
  for(auto rva:viewTables){
   auto p=reinterpret_cast<void**>(c+rva)+slot;
   if(readable(p,sizeof(void*)))swap(p,reinterpret_cast<void*>(&capture),reinterpret_cast<void*>(original));
  }
 }
 installed=false;wanted=false;latest={};
}
}
