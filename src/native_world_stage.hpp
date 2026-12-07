#pragma once
#include "source_camera.hpp"
#include "plugin_lifetime.hpp"
#include "native_world_policy.hpp"
#include "native_world_geometry.hpp"
#include "native_world_source_text.hpp"
#include <memory>
#include <mutex>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
namespace dango::native_world {
using namespace source_camera;
// All RVAs are backed by the exact uploaded PE files, not guessed SDK slots.
inline constexpr uintptr_t viewTables[]={0x58ca74,0x5a45cc,0x5c142c};
inline constexpr unsigned stageSlot=34;
inline constexpr uintptr_t stageOriginalRva=0x1cb870,stageCallRva=0x1d73e5,stageReturnRva=0x1d73f2;
inline constexpr uintptr_t renderGlobalRva=0x735e48,renderObjectRva=0x428f6c,renderTableRva=0x3778dc,matrixRva=0x1161a0;
inline constexpr uintptr_t triangleRva=0x3e39d0,triangleInternalRva=0x3e3490;
inline constexpr uintptr_t materialGlobalRva=0x88b7f0,standardMaterialGlobalRva=0x88b7f4;
inline constexpr unsigned matrixSlot=53,materialContextSlot=96,queueSlot=142;
inline constexpr uint32_t materialTimestamp=0x6a440dbf,materialImageSize=0x13d000;
inline constexpr uintptr_t materialTableRva=0x9c824,materialContextRva=0xd960,hardwareTableRva=0x9eb6c,queuedTableRva=0x9bf9c,releaseRva=0x150e0,hardwareQueueRva=0x22990,queuedQueueRva=0x23cd0;
using StageFn=void(__thiscall*)(void*,const void*);
using MatrixFn=void(__thiscall*)(void*,const void*,Matrix4*,Matrix4*,Matrix4*,Matrix4*);
using TriangleFn=void(__cdecl*)(const Vec3*,const Vec3*,const Vec3*,uint32_t,bool);
using ContextFn=void*(__thiscall*)(void*);
using ReleaseFn=int(__thiscall*)(void*);
using QueueFn=void*(__thiscall*)(void*);
using ScreenFn=void(__thiscall*)(void*,int&,int&);
static_assert(sizeof(Vec3)==12&&sizeof(Matrix4)==64,"Source native geometry ABI");
inline std::mutex installMutex;
inline StageFn original=nullptr;
inline bool installed=false;
inline unsigned installedCount=0;
inline std::atomic<int> mode{0};
inline std::shared_ptr<const Layout> published=std::make_shared<const Layout>();
inline thread_local world_follow::Heading nativeHeading{};
inline void publish(Layout next){if(next.glyphs.size()>64)next.glyphs.resize(64);std::atomic_store_explicit(&published,std::make_shared<const Layout>(std::move(next)),std::memory_order_release);}
inline void clearLayout(){std::atomic_store(&published,std::make_shared<const Layout>());nativeHeading.reset();}
inline std::atomic<bool> contextFault{false};
struct Counters {
 std::atomic<uint64_t> presents{0},calls{0},mainCalls{0},scopeMiss{0},rectMiss{0},nativeMatrix{0},matrixMiss{0},materialMiss{0},direct{0},queued{0},submitted{0},glyphFrames{0},glyphQuads{0},glyphStale{0},glyphInvalid{0},glyphMasked{0},glyphMaskMiss{0};
};
inline Counters stats;
inline std::atomic<int> lastMaterialFailure{-1};
inline int lastInstallFailure=-1;
inline bool bytesAt(const void* p,const unsigned char* bytes,size_t n){return readable(p,n)&&!std::memcmp(p,bytes,n);}
inline bool swapSlot(void** slot,void* old,void* next){
 DWORD protection=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protection))return false;
 auto actual=InterlockedCompareExchangePointer(slot,next,old);DWORD ignored=0;VirtualProtect(slot,sizeof(void*),protection,&ignored);return actual==old;
}
inline void installFailure(int code,const char* detail){if(lastInstallFailure==code)return;lastInstallFailure=code;log(std::string("NativeWorld N1 install refused: ")+detail);}
inline void materialFailure(int code,const char* detail){++stats.materialMiss;if(lastMaterialFailure.exchange(code)!=code)log(std::string("NativeWorld N2 material refused: ")+detail);}
inline bool validTable(void* obj,uintptr_t expected,unsigned slot,uintptr_t fn){
 if(!readable(obj,sizeof(void*)))return false;auto vt=*reinterpret_cast<void***>(obj);
 return reinterpret_cast<uintptr_t>(vt)==expected&&readable(vt,(slot+1)*sizeof(void*))&&reinterpret_cast<uintptr_t>(vt[slot])==fn&&executable(vt[slot]);
}
inline void* loadGlobal(uintptr_t address){auto p=reinterpret_cast<void**>(address);return readable(p,sizeof(void*))?*p:nullptr;}
inline bool materialProfile(HMODULE module){
 if(!module||!readable(module,sizeof(IMAGE_DOS_HEADER)))return false;
 auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
 if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<0||dos->e_lfanew>1024*1024)return false;
 auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(module)+dos->e_lfanew);
 return readable(nt,sizeof(*nt))&&nt->Signature==IMAGE_NT_SIGNATURE&&nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386&&nt->FileHeader.TimeDateStamp==materialTimestamp&&nt->OptionalHeader.SizeOfImage==materialImageSize;
}
// GetRenderContext acquires one reference. Only call after verifying its actual
// implementation and both client globals. Release exactly that reference.
inline bool materialContext(bool& queued){
 if(contextFault.load())return false;
 auto module=GetModuleHandleW(L"materialsystem.dll");
 if(!materialProfile(module)){materialFailure(1,"unverified materialsystem.dll PE identity; stage-only");return false;}
 auto m=reinterpret_cast<uintptr_t>(module),c=reinterpret_cast<uintptr_t>(clientModule);
 auto material=loadGlobal(c+materialGlobalRva),standard=loadGlobal(c+standardMaterialGlobalRva);
 if(!validTable(material,m+materialTableRva,materialContextSlot,m+materialContextRva)||
    !validTable(standard,m+materialTableRva,materialContextSlot,m+materialContextRva)){materialFailure(2,"client material interface globals or vtable differ");return false;}
 auto fn=reinterpret_cast<ContextFn>(m+materialContextRva);auto ctx=fn(material);
 if(!readable(ctx,sizeof(void*))){materialFailure(3,"GetRenderContext returned no readable object");return false;}
 auto vt=*reinterpret_cast<void***>(ctx);
 // The binary contract establishes Release at slot 1 for both contexts.
 if(!readable(vt,2*sizeof(void*))||reinterpret_cast<uintptr_t>(vt[1])!=m+releaseRva){
  contextFault=true;materialFailure(4,"unknown context release ABI; stop probing to avoid repeated reference acquisition");return false;
 }
 struct Ref{void* ctx;ReleaseFn release;~Ref(){release(ctx);}} ref{ctx,reinterpret_cast<ReleaseFn>(vt[1])};
 auto t=reinterpret_cast<uintptr_t>(vt);bool isQueued=t==m+queuedTableRva;
 if((!isQueued&&t!=m+hardwareTableRva)||!readable(vt,(queueSlot+1)*sizeof(void*))||
   reinterpret_cast<uintptr_t>(vt[queueSlot])!=m+(isQueued?queuedQueueRva:hardwareQueueRva)){materialFailure(5,"unverified hardware/queued context table");return false;}
 auto q=reinterpret_cast<QueueFn>(vt[queueSlot])(ctx);if(bool(q)!=isQueued){materialFailure(6,"context kind and GetCallQueue disagree");return false;}
 if(q&&!readable(q,sizeof(void*))){materialFailure(7,"queue pointer unreadable");return false;}
 queued=isQueued;lastMaterialFailure=-1;return true;
}
inline void __fastcall postView(void* self,void*,const void* view){
#if defined(_MSC_VER)
 auto ret=reinterpret_cast<uintptr_t>(_ReturnAddress());
#else
 auto ret=reinterpret_cast<uintptr_t>(__builtin_return_address(0));
#endif
 // Native PostViewDrawScene is a ret 4 on all three checked tables.
 if(original)original(self,view);
 int active=mode.load(std::memory_order_acquire);if(!active)return;
 lifetime::Guard lease;if(!lease)return;
 ++stats.calls;
 auto c=reinterpret_cast<uintptr_t>(clientModule),e=reinterpret_cast<uintptr_t>(engineModule);
 if(ret!=c+stageReturnRva)return;
 ++stats.mainCalls;
 if(renderScope!=1||!hooked){++stats.scopeMiss;return;}
 try{
  if(!readable(view,0xd0)){++stats.rectMiss;return;}
  auto bytes=static_cast<const unsigned char*>(view);int x=0,y=0,w=0,h=0,sw=0,sh=0;
  std::memcpy(&x,bytes,4);std::memcpy(&y,bytes+8,4);std::memcpy(&w,bytes+16,4);std::memcpy(&h,bytes+24,4);
  if(!readable(engine,sizeof(void*))){++stats.rectMiss;return;}
  auto et=*reinterpret_cast<void***>(engine);
  if(!readable(et,(LoadingSlot+1)*sizeof(void*))){++stats.rectMiss;return;}
  using BoolFn=bool(__thiscall*)(void*);
  if(!reinterpret_cast<BoolFn>(et[InGameSlot])(engine)||reinterpret_cast<BoolFn>(et[LoadingSlot])(engine)){++stats.rectMiss;return;}
  reinterpret_cast<ScreenFn>(et[ScreenSizeSlot])(engine,sw,sh);
  if(!primaryRect(x,y,w,h,sw,sh)){++stats.rectMiss;return;}
  auto render=loadGlobal(c+renderGlobalRva);
  if(reinterpret_cast<uintptr_t>(render)!=e+renderObjectRva||!validTable(render,e+renderTableRva,matrixSlot,e+matrixRva)){++stats.matrixMiss;return;}
  GameCameraFrame f;f.active=1;f.epoch=epoch;f.width=unsigned(w);f.height=unsigned(h);f.tick=GetTickCount64();
  Matrix4 proj{},pixels{};reinterpret_cast<MatrixFn>(e+matrixRva)(render,view,&f.worldToView,&proj,&f.worldToClip,&pixels);
  CameraPose pose;Quad quad;
  if(!usableCamera(f,f.tick,pose)||((active!=4&&active!=5)&&!makeQuad(pose,probeDistance(active),quad))){++stats.matrixMiss;return;}
  ++stats.nativeMatrix;
  bool queued=false;if(!materialContext(queued))return;
  if(queued)++stats.queued;else ++stats.direct;
  // RenderTriangle owns its queued argument payload: no plugin callback and no
  // borrowed pointer crosses the game's render-queue boundary.
  auto tri=reinterpret_cast<TriangleFn>(c+triangleRva);
  auto drawQuad=[&](const std::array<Vec3,4>& v,uint32_t color,bool depth){
   tri(&v[0],&v[1],&v[2],color,depth);tri(&v[2],&v[1],&v[3],color,depth);
   tri(&v[2],&v[1],&v[0],color,depth);tri(&v[3],&v[1],&v[2],color,depth);
  };
  if(active!=4&&active!=5){
   const uint32_t color=active==1?0xe050ff70u:active==2?0xe0ffcc40u:0xffff40ffu;
   drawQuad(quad.vertices,color,probeDepth(active));++stats.submitted;
  }else{
   auto ready=std::atomic_load_explicit(&published,std::memory_order_acquire);
   if(!ready||!validLayout(*ready,f.epoch,f.tick)){++stats.glyphStale;return;}
   if(!nativeHeading.update(f,pose,f.tick,ready->followMs)){++stats.glyphInvalid;return;}
   ++stats.glyphFrames;
   unsigned drawn=0;
   std::vector<dango::native_world::TextQuad> textured;
   std::vector<GlyphGeometry> fallbacks;
   if(active==5)textured.reserve(ready->glyphs.size());
   const auto mat=GetModuleHandleW(L"materialsystem.dll");
   bool nativeReady=active==5&&!queued&&mat&&
     native_text::initialize(c,reinterpret_cast<uintptr_t>(mat),loadGlobal(c+standardMaterialGlobalRva));
   for(const auto& glyph:ready->glyphs){
    GlyphGeometry world{};
    if(!glyphGeometry(nativeHeading,*ready,glyph,world)){++stats.glyphInvalid;continue;}
    if(glyph.mask&&glyph.mask->valid())++stats.glyphMasked;else ++stats.glyphMaskMiss;
    if(nativeReady&&glyph.mask&&glyph.mask->valid()){
     auto placement=native_text::atlas.locate(glyph.mask);
     dango::native_world::TextQuad mapped{};
     if(placement&&makeTextQuad(world,placement->uv,placement->page,mapped)){
      textured.push_back(mapped);++drawn;continue;
     }
    }
    if(active==5)fallbacks.push_back(world);
    else drawQuad(world.points,glyph.color,true);
    ++drawn;
   }
   bool submitted=false;
   if(active==5&&!textured.empty()){
    const auto previous=native_text::texturedQuads.load();
    bool ok=native_text::draw(textured,queued);
    submitted=ok||native_text::texturedQuads.load()!=previous;
    if(!ok&&!submitted){
     for(const auto& q:textured) {
      std::array<Vec3,4> points{};for(unsigned k=0;k<4;++k)points[k]=q.vertices[k].position;
      drawQuad(points,q.vertices[0].argb,true);
     }
     submitted=true;
    }
   }
   for(const auto& q:fallbacks){drawQuad(q.points,q.color,true);submitted=true;}
   stats.glyphQuads+=drawn;
   if(drawn&&(active!=5||submitted))++stats.submitted;
  }
 }catch(...){++stats.matrixMiss;}
}
inline bool connect(){
 std::lock_guard<std::mutex> guard(installMutex);
 if(installed)return true;
 if(!hooked||!clientModule||!engineModule)return false;
 auto c=reinterpret_cast<uintptr_t>(clientModule),e=reinterpret_cast<uintptr_t>(engineModule);
 const unsigned char callsite[]={0x8b,0x03,0x8b,0x90,0x88,0,0,0,0x57,0x8b,0xcb,0xff,0xd2};
 const unsigned char stage[]={0xc2,0x04,0x00};
 const unsigned char matrix[]={0x55,0x8b,0xec,0x8b,0x45,0x10,0x8b,0x4d,0x0c};
 const unsigned char tri[]={0x55,0x8b,0xec,0xe8,0xa8,0xe4,0xff,0xff,0x80,0x7d,0x18,0};
 const unsigned char triInternal[]={0x55,0x8b,0xec,0x81,0xec,0x2c,0x02,0,0};
 if(!bytesAt(reinterpret_cast<void*>(c+stageCallRva),callsite,sizeof(callsite))||!bytesAt(reinterpret_cast<void*>(c+stageOriginalRva),stage,sizeof(stage))){installFailure(1,"PostViewDrawScene callsite or entry mismatch");return false;}
 if(!bytesAt(reinterpret_cast<void*>(e+matrixRva),matrix,sizeof(matrix))||!bytesAt(reinterpret_cast<void*>(c+triangleRva),tri,sizeof(tri))||!bytesAt(reinterpret_cast<void*>(c+triangleInternalRva),triInternal,sizeof(triInternal))){installFailure(2,"matrix or native triangle ABI fingerprint mismatch");return false;}
 original=reinterpret_cast<StageFn>(c+stageOriginalRva);
 auto target=reinterpret_cast<void*>(&postView);auto expected=reinterpret_cast<void*>(original);
 unsigned n=0;
 for(auto rva:viewTables){
  auto table=reinterpret_cast<void**>(c+rva);
  if(!readable(table,(stageSlot+1)*sizeof(void*))||table[stageSlot]!=expected){installFailure(3,"known CViewRender vtable already replaced or unreadable");return false;}
 }
 for(auto rva:viewTables){auto slot=reinterpret_cast<void**>(c+rva)+stageSlot;
  if(!swapSlot(slot,expected,target)){
   for(unsigned i=0;i<n;++i)swapSlot(reinterpret_cast<void**>(c+viewTables[i])+stageSlot,target,expected);
   installFailure(4,"could not patch verified stage slots");return false;
  }++n;
 }
 installedCount=n;installed=true;lastInstallFailure=-1;
 log("NativeWorld N1-N4C: verified PostViewDrawScene[34], 3/3 tables; F7 OFF/64/250/NO-Z/geometry/textured; guarded native materials");
 return true;
}
inline void stop(){
 mode=0;clearLayout();std::lock_guard<std::mutex> guard(installMutex);if(!installed||!clientModule)return;
 auto c=reinterpret_cast<uintptr_t>(clientModule);
 for(auto rva:viewTables){auto slot=reinterpret_cast<void**>(c+rva)+stageSlot;if(readable(slot,sizeof(void*)))swapSlot(slot,reinterpret_cast<void*>(&postView),reinterpret_cast<void*>(original));}
 installed=false;installedCount=0;native_text::release();
}
inline bool testing(){return mode.load(std::memory_order_acquire)!=0;}
inline void summary(const char* reason){
 log(std::string("NativeWorld N1-N3 ")+reason+" mode="+std::to_string(mode.load())+" presents="+std::to_string(stats.presents.load())+" calls="+std::to_string(stats.calls.load())+" main="+std::to_string(stats.mainCalls.load())+" scope_miss="+std::to_string(stats.scopeMiss.load())+" rect_miss="+std::to_string(stats.rectMiss.load())+" matrix="+std::to_string(stats.nativeMatrix.load())+" matrix_miss="+std::to_string(stats.matrixMiss.load())+" material_miss="+std::to_string(stats.materialMiss.load())+" direct="+std::to_string(stats.direct.load())+" queued="+std::to_string(stats.queued.load())+" submitted="+std::to_string(stats.submitted.load())+" lyric_frames="+std::to_string(stats.glyphFrames.load())+" lyric_quads="+std::to_string(stats.glyphQuads.load())+" lyric_stale="+std::to_string(stats.glyphStale.load())+" lyric_invalid="+std::to_string(stats.glyphInvalid.load())+" glyph_masked="+std::to_string(stats.glyphMasked.load())+" mask_miss="+std::to_string(stats.glyphMaskMiss.load())+" text_quads="+std::to_string(native_text::texturedQuads.load())+" text_batches="+std::to_string(native_text::texturedBatches.load())+" text_pages="+std::to_string(native_text::gpuPages.size())+" text_uploads="+std::to_string(native_text::uploads.load())+" text_regen="+std::to_string(native_text::regenCalls.load())+" text_fails="+std::to_string(native_text::failures.load())+" text_queued="+std::to_string(native_text::queueDraws.load())+" text_deferred="+std::to_string(native_text::queueDeferred.load()));
}
inline void poll(){
 static bool previous=false;static uint64_t nextLog=0;
 bool down=(GetAsyncKeyState(VK_F7)&0x8000)!=0;
 if(down&&!previous){summary("before-switch");int next=nextMode(mode.load());mode.store(next,std::memory_order_release);log("NativeWorld N4-C probe mode="+std::to_string(next)+" phase="+modeLabel(next)+" distance="+std::to_string(probeDistance(next)));if(next&&!installed)connect();nextLog=0;}
 previous=down;if(!testing())return;++stats.presents;
 auto tick=GetTickCount64();if(tick>=nextLog){nextLog=tick+5000;summary("periodic");}
}
}
