#pragma once
#include "source_camera.hpp"
#include "world_follow_d3d.hpp"
#include "native_scene_policy.hpp"
#if defined(_MSC_VER)
#include <intrin.h>
#endif
namespace dango::native_scene {
using namespace source_camera;
constexpr uintptr_t modeArrayRva=0x7b1b8c,modeTableRva=0x5bd504,modeOriginalRva=0xc2f50,mainReturnRva=0x1d7525;
constexpr uintptr_t renderObjectRva=0x428f6c,renderTableRva=0x3778dc,matrixRva=0x1161a0;
constexpr unsigned modeSlot=36,matrixSlot=53;
using ModeFn=void(__thiscall*)(void*,const void*);
using MatrixFn=void(__thiscall*)(void*,const void*,Matrix4*,Matrix4*,Matrix4*,Matrix4*);
inline ModeFn original=nullptr;inline MatrixFn matrices=nullptr;inline void* renderView=nullptr;inline void** modeTable=nullptr;
inline bool installed=false;
struct Sample {GameCameraFrame frame{};CameraPose pose{};uint64_t token=0;uintptr_t rt=0,ds=0;bool valid=false;};
inline thread_local Sample sample{};
inline thread_local uint64_t callbacks=0,captured=0,matched=0,conflictRecovered=0,unmatched=0,wrongPair=0;
inline thread_local float maxXY=0,maxZ=0;
inline bool bytesAt(const void* p,const unsigned char* bytes,size_t size){return readable(p,size)&&!std::memcmp(p,bytes,size);}
inline bool swapSlot(void** slot,void* from,void* to){
 DWORD protection=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protection))return false;
 auto actual=InterlockedCompareExchangePointer(slot,to,from);DWORD ignored=0;VirtualProtect(slot,sizeof(void*),protection,&ignored);return actual==from;
}
inline void __fastcall preView(void* self,void*,const void* view){
#if defined(_MSC_VER)
 auto ret=reinterpret_cast<uintptr_t>(_ReturnAddress());
#else
 auto ret=reinterpret_cast<uintptr_t>(__builtin_return_address(0));
#endif
 auto fn=original;if(fn)fn(self,view);
 if(ret!=reinterpret_cast<uintptr_t>(clientModule)+mainReturnRva||renderScope!=1)return;
 auto* dev=world_follow::armed.load(std::memory_order_acquire);
 if(!dev||world_follow::renderThread.load()!=GetCurrentThreadId()||world_follow::attempted)return;
 lifetime::Guard guard;if(!guard)return;
 ++callbacks;sample={};
 try{
  // CViewSetup is passed intact; the matching binary copies 0xd0 bytes.
  if(!matrices||!renderView||!readable(view,0xd0))return;
  int x=0,y=0,w=0,h=0;auto b=static_cast<const unsigned char*>(view);
  std::memcpy(&x,b,4);std::memcpy(&y,b+8,4);std::memcpy(&w,b+16,4);std::memcpy(&h,b+24,4);
  if(x||y||w<=0||h<=0||unsigned(w)!=world_follow::width||unsigned(h)!=world_follow::height)return;
  D3DVIEWPORT9 vp{};if(FAILED(dev->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=unsigned(w)||vp.Height!=unsigned(h)||vp.MinZ!=0||vp.MaxZ!=1)return;
  world_follow::Ref<IDirect3DSurface9> rt,ds;D3DSURFACE_DESC a{},z{};
  if(FAILED(dev->GetRenderTarget(0,&rt.p))||!rt.p||FAILED(rt.p->GetDesc(&a))||!world_follow::hdr(a.Format)||a.Width!=unsigned(w)||a.Height!=unsigned(h)||
     FAILED(dev->GetDepthStencilSurface(&ds.p))||!ds.p||FAILED(ds.p->GetDesc(&z))||z.Width!=a.Width||z.Height!=a.Height||z.MultiSampleType!=a.MultiSampleType||z.MultiSampleQuality!=a.MultiSampleQuality)return;
  world_follow::Ref<IUnknown> r,d;r.p=depth_calibration::identity(rt.p);d.p=depth_calibration::identity(ds.p);if(!r.p||!d.p)return;
  GameCameraFrame f;f.active=1;f.epoch=epoch;f.width=unsigned(w);f.height=unsigned(h);f.tick=GetTickCount64();
  Matrix4 projection{},pixels{};matrices(renderView,view,&f.worldToView,&projection,&f.worldToClip,&pixels);
  CameraPose pose;depth_calibration::Projection signature{};
  if(!usableCamera(f,f.tick,pose)||!depth_calibration::projection(f.worldToClip,signature))return;
  sample={f,pose,world_follow::frames,reinterpret_cast<uintptr_t>(r.p),reinterpret_cast<uintptr_t>(d.p),true};++captured;
 }catch(...){sample={};}
}
inline bool connect(){
 if(installed)return true;if(!hooked||!clientModule||!engineModule)return false;
 auto c=reinterpret_cast<uintptr_t>(clientModule),e=reinterpret_cast<uintptr_t>(engineModule);
 const unsigned char callsite[]={0x8b,0x82,0x90,0x00,0x00,0x00,0x57,0xff,0xd0};
 const unsigned char modeEntry[]={0xc2,0x04,0x00};
 const unsigned char matrixEntry[]={0x55,0x8b,0xec,0x8b,0x45,0x10,0x8b,0x4d,0x0c};
 if(!bytesAt(reinterpret_cast<void*>(c+mainReturnRva-sizeof(callsite)),callsite,sizeof(callsite))||
    !bytesAt(reinterpret_cast<void*>(c+modeOriginalRva),modeEntry,sizeof(modeEntry))||
    !bytesAt(reinterpret_cast<void*>(e+matrixRva),matrixEntry,sizeof(matrixEntry)))return false;
 // Confirm both actual split-screen ClientMode objects use the expected table.
 auto modes=reinterpret_cast<void**>(c+modeArrayRva);if(!readable(modes,2*sizeof(void*)))return false;
 auto table=reinterpret_cast<void**>(c+modeTableRva);
 bool found=false;for(unsigned i=0;i<2;++i)if(modes[i]&&readable(modes[i],sizeof(void*))&&*reinterpret_cast<void***>(modes[i])==table)found=true;
 if(!found||!readable(table,(modeSlot+1)*sizeof(void*))||table[modeSlot]!=reinterpret_cast<void*>(c+modeOriginalRva))return false;
 using Factory=void*(__cdecl*)(const char*,int*);
 auto factory=reinterpret_cast<Factory>(GetProcAddress(engineModule,"CreateInterface"));if(!factory)return false;
 auto rv=factory("VEngineRenderView013",nullptr);
 if(rv!=reinterpret_cast<void*>(e+renderObjectRva)||!readable(rv,sizeof(void*)))return false;
 auto vt=*reinterpret_cast<void***>(rv);
 if(vt!=reinterpret_cast<void**>(e+renderTableRva)||!readable(vt,(matrixSlot+1)*sizeof(void*))||vt[matrixSlot]!=reinterpret_cast<void*>(e+matrixRva))return false;
 original=reinterpret_cast<ModeFn>(table[modeSlot]);matrices=reinterpret_cast<MatrixFn>(vt[matrixSlot]);renderView=rv;modeTable=table;
 if(!swapSlot(table+modeSlot,reinterpret_cast<void*>(original),reinterpret_cast<void*>(&preView)))return false;
 installed=true;log("NativeScene S1: verified PreRenderViewModels[36] + GetMatricesForView[53]");return true;
}
inline void stop(){if(installed&&modeTable)swapSlot(modeTable+modeSlot,reinterpret_cast<void*>(&preView),reinterpret_cast<void*>(original));installed=false;sample={};}
inline bool select(const GameCameraFrame& current,const CameraPose& currentPose,const depth_calibration::ProjectionKey& key,Matrix4& out){
 if(!sample.valid||sample.token!=world_follow::frames||sample.frame.epoch!=current.epoch||sample.frame.width!=key.width||sample.frame.height!=key.height)return false;
 if(sample.rt!=key.rt||sample.ds!=key.ds){++wrongPair;return false;}
 if(!depth_calibration::sceneCompatible(sample.frame.worldToClip,current.worldToClip,currentPose))return false;
 const auto* candidates=depth_calibration::boundaryCandidates;depth_calibration::Delta delta{};
 if(!candidates||!candidates->corroborate(sample.frame.worldToClip,sample.pose,delta)){++unmatched;return false;}
 out=sample.frame.worldToClip;++matched;maxXY=std::max(maxXY,delta.xy);maxZ=std::max(maxZ,delta.z);if(depth_calibration::ambiguous)++conflictRecovered;
 return true;
}
}
