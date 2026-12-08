#pragma once
#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include "present_broker/runtime.hpp"
#include "plugin_lifetime.hpp"
#include "world_follow_motion.hpp"
#include "depth_calibration_d3d.hpp"
namespace dango::world_follow {
template<class T> struct Ref {T* p=nullptr;~Ref(){if(p)p->Release();}Ref()=default;Ref(const Ref&)=delete;Ref& operator=(const Ref&)=delete;};
enum class Result {Unavailable,Handled,RestoreFailed};
using Draw=Result(*)(IDirect3DDevice9*,unsigned,unsigned);
inline std::atomic<IDirect3DDevice9*> armed{nullptr};
inline std::atomic<DWORD> renderThread{0};
inline std::atomic<bool> fault{false};
inline thread_local IDirect3DDevice9* installed=nullptr;
inline thread_local IDirect3DDevice9* diagnosticInstalled=nullptr;
inline thread_local IDirect3DStateBlock9* block=nullptr;
inline thread_local IDirect3DDevice9* blockOwner=nullptr;
inline thread_local unsigned width=0,height=0,maxTargets=0;
inline thread_local bool attempted=false,handled=false,busy=false,occlusion=true;
// True only once a D3D DrawPrimitiveUP call could have reached the driver.
// Used to avoid falsely calling an exception before the first draw "handled".
inline thread_local bool drawMayHaveIssued=false;
inline thread_local uint64_t drawExceptions=0;
// Legacy shader sampling is a *recovery* path when the current F7 stage is
// unavailable. Once stage projection is verified, avoid repeated indexed draw
// interception and cViewProj scans while the scene is stable.
inline thread_local bool needsLegacySample=true;
inline void noteSceneProjection(bool valid){needsLegacySample=!valid;}
inline thread_local uint64_t frames=0,hits=0,success=0,verified=0,missing=0,conflicts=0;
inline Draw draw=nullptr;
// F7 single-stage drawing uses a separate reusable state block; its normal
// path does not require SetViewport hooks or legacy shader sampling.
inline thread_local IDirect3DStateBlock9* stageBlock=nullptr;
inline thread_local IDirect3DDevice9* stageOwner=nullptr;
inline thread_local unsigned stageMaxTargets=0;
inline thread_local bool stageBusy=false;
inline thread_local uint64_t stageAttempts=0,stageSubmitted=0,stageUnavailable=0;
inline thread_local uint64_t stageTargetRejected=0,stageFormatRejected=0,stageStateRejected=0,stageRestoreFailed=0;
inline void releaseStage(){
 if(stageBlock){stageBlock->Release();stageBlock=nullptr;}
 stageOwner=nullptr;stageMaxTargets=0;stageBusy=false;
}
inline void disarm(){armed.store(nullptr,std::memory_order_release);}
inline void release(){disarm();releaseStage();needsLegacySample=true;if(!block&&!blockOwner){attempted=handled=false;return;}depth_calibration::clear();if(block)block->Release();block=nullptr;blockOwner=nullptr;width=height=maxTargets=0;attempted=handled=false;}
inline bool hdr(D3DFORMAT f){return f==D3DFMT_A16B16G16R16F||f==D3DFMT_A32B32G32R32F||f==D3DFMT_A2R10G10B10||f==D3DFMT_A2B10G10R10;}
// HDR was an A2V SetViewport heuristic, not a requirement for a verified
// native F7 PostViewDrawScene pass. Accept only conventional color targets.
// Never draw into depth/stencil, bump, compressed or unknown formats.
inline bool stageColorFormat(D3DFORMAT f){
 switch(f){
  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
  case D3DFMT_A8B8G8R8:
  case D3DFMT_X8B8G8R8:
  case D3DFMT_A16B16G16R16F:
  case D3DFMT_A32B32G32R32F:
  case D3DFMT_A2R10G10B10:
  case D3DFMT_A2B10G10R10:
  case D3DFMT_R5G6B5:
  case D3DFMT_A1R5G5B5:
   return true;
  default:return false;
 }
}
inline bool setup(IDirect3DDevice9* d){
 bool ok=true;auto c=[&](HRESULT hr){if(FAILED(hr))ok=false;};
 c(d->SetVertexShader(nullptr));c(d->SetPixelShader(nullptr));c(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1));
 for(auto p:{std::pair<D3DRENDERSTATETYPE,DWORD>{D3DRS_ZENABLE,occlusion?D3DZB_TRUE:D3DZB_FALSE},{D3DRS_ZWRITEENABLE,FALSE},{D3DRS_ZFUNC,D3DCMP_LESSEQUAL},{D3DRS_COLORWRITEENABLE,7},{D3DRS_ALPHABLENDENABLE,TRUE},{D3DRS_SRCBLEND,D3DBLEND_SRCALPHA},{D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA},{D3DRS_BLENDOP,D3DBLENDOP_ADD},{D3DRS_SEPARATEALPHABLENDENABLE,FALSE},{D3DRS_ALPHATESTENABLE,FALSE},{D3DRS_STENCILENABLE,FALSE},{D3DRS_SCISSORTESTENABLE,FALSE},{D3DRS_FOGENABLE,FALSE},{D3DRS_LIGHTING,FALSE},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_FILLMODE,D3DFILL_SOLID},{D3DRS_CLIPPLANEENABLE,0},{D3DRS_DEPTHBIAS,0},{D3DRS_SLOPESCALEDEPTHBIAS,0},{D3DRS_SRGBWRITEENABLE,FALSE}})c(d->SetRenderState(p.first,p.second));
 for(auto p:{std::pair<D3DTEXTURESTAGESTATETYPE,DWORD>{D3DTSS_COLOROP,D3DTOP_MODULATE},{D3DTSS_ALPHAOP,D3DTOP_MODULATE},{D3DTSS_COLORARG1,D3DTA_TEXTURE},{D3DTSS_COLORARG2,D3DTA_DIFFUSE},{D3DTSS_ALPHAARG1,D3DTA_TEXTURE},{D3DTSS_ALPHAARG2,D3DTA_DIFFUSE},{D3DTSS_TEXCOORDINDEX,0},{D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE}})c(d->SetTextureStageState(0,p.first,p.second));
 c(d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));c(d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE));
 for(auto p:{std::pair<D3DSAMPLERSTATETYPE,DWORD>{D3DSAMP_MINFILTER,D3DTEXF_LINEAR},{D3DSAMP_MAGFILTER,D3DTEXF_LINEAR},{D3DSAMP_MIPFILTER,D3DTEXF_NONE},{D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP},{D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP},{D3DSAMP_SRGBTEXTURE,FALSE}})c(d->SetSamplerState(0,p.first,p.second));
 return ok;
}
inline void candidate(IDirect3DDevice9* d,const D3DVIEWPORT9& next){
 D3DVIEWPORT9 vp{};if(FAILED(d->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=width||vp.Height!=height||!boundary(vp.MinZ,vp.MaxZ,next.MinZ,next.MaxZ))return;
 Ref<IDirect3DSurface9> rt,ds;D3DSURFACE_DESC a{},b{};
 if(FAILED(d->GetRenderTarget(0,&rt.p))||!rt.p||FAILED(rt.p->GetDesc(&a))||!hdr(a.Format)||a.Width!=width||a.Height!=height||
 FAILED(d->GetDepthStencilSurface(&ds.p))||!ds.p||FAILED(ds.p->GetDesc(&b))||a.Width!=b.Width||a.Height!=b.Height||a.MultiSampleType!=b.MultiSampleType||a.MultiSampleQuality!=b.MultiSampleQuality||!maxTargets)return;
 for(unsigned i=1;i<maxTargets;++i){Ref<IDirect3DSurface9> extra;auto hr=d->GetRenderTarget(i,&extra.p);if(extra.p||(FAILED(hr)&&hr!=D3DERR_NOTFOUND))return;}
 attempted=true;++hits;depth_calibration::boundary(rt.p,ds.p);
 if(depth_calibration::sampling){if(!depth_calibration::matched)++missing;else ++verified;if(depth_calibration::ambiguous)++conflicts;}
 Ref<IDirect3DVertexBuffer9> stream;UINT offset=0,stride=0;
 if(!block||FAILED(block->Capture())||FAILED(d->GetStreamSource(0,&stream.p,&offset,&stride)))return;
 Result result=Result::Unavailable;
 drawMayHaveIssued=false;
 try{if(setup(d)&&draw)result=draw(d,width,height);}
 catch(...){
  ++drawExceptions;
  result=suppressFallbackAfterException(drawMayHaveIssued)
    ?Result::Handled:Result::Unavailable;
 }
 auto restored=block->Apply();auto streamRestored=d->SetStreamSource(0,stream.p,offset,stride);
 if(FAILED(restored)||FAILED(streamRestored)||result==Result::RestoreFailed){fault=true;disarm();handled=true;return;}
 handled=result==Result::Handled;if(handled)++success;
}
// Called only from the verified F7 PostViewDrawScene callback, *after* its
// native matrix and current device identity were validated. The original
// Source engine callback has already run. Keep all D3D mutations inside the
// captured state; DrawPrimitiveUP unbinds stream 0 so restore it explicitly.
inline bool stageCandidate(IDirect3DDevice9* d,const GameCameraFrame& frame,
                           Draw submit,bool depthTest){
 ++stageAttempts;
 if(!d||!submit||!frame.active||!frame.width||!frame.height||
    stageBusy||fault.load(std::memory_order_acquire)){
  ++stageUnavailable;return false;
 }
 D3DVIEWPORT9 vp{};
 Ref<IDirect3DSurface9> rt,ds;
 D3DSURFACE_DESC color{},depth{};
 if(FAILED(d->GetViewport(&vp))||vp.X||vp.Y||
    vp.Width!=frame.width||vp.Height!=frame.height||
    std::abs(vp.MinZ)>.0001f||std::abs(vp.MaxZ-1.f)>.0001f||
    FAILED(d->GetRenderTarget(0,&rt.p))||!rt.p||
    FAILED(d->GetDepthStencilSurface(&ds.p))||!ds.p||
    FAILED(rt.p->GetDesc(&color))||FAILED(ds.p->GetDesc(&depth))||
    color.Width!=frame.width||color.Height!=frame.height||
    depth.Width!=frame.width||depth.Height!=frame.height||
    color.MultiSampleType!=depth.MultiSampleType||
    color.MultiSampleQuality!=depth.MultiSampleQuality){
  ++stageTargetRejected;return false;
 }
 if(!stageColorFormat(color.Format)){
  ++stageFormatRejected;return false;
 }
 if(stageOwner!=d){releaseStage();stageOwner=d;}
 if(!stageMaxTargets){
  D3DCAPS9 caps{};
  if(FAILED(d->GetDeviceCaps(&caps))||!caps.NumSimultaneousRTs){
   ++stageTargetRejected;return false;
  }
  stageMaxTargets=std::min<unsigned>(caps.NumSimultaneousRTs,4);
 }
 for(unsigned i=1;i<stageMaxTargets;++i){
  Ref<IDirect3DSurface9> extra;
  auto hr=d->GetRenderTarget(i,&extra.p);
  if(extra.p||(FAILED(hr)&&hr!=D3DERR_NOTFOUND)){
   ++stageTargetRejected;return false;
  }
 }
 if(!stageBlock&&(FAILED(d->CreateStateBlock(D3DSBT_ALL,&stageBlock))||!stageBlock)){
  ++stageStateRejected;return false;
 }
 Ref<IDirect3DVertexBuffer9> stream;
 UINT offset=0,stride=0;
 if(FAILED(stageBlock->Capture())||
    FAILED(d->GetStreamSource(0,&stream.p,&offset,&stride))){
  ++stageStateRejected;return false;
 }
 struct BusyGuard{bool& flag;explicit BusyGuard(bool& f):flag(f){flag=true;}~BusyGuard(){flag=false;}} busyGuard(stageBusy);
 occlusion=depthTest;
 drawMayHaveIssued=false;
 Result result=Result::Unavailable;
 try{if(setup(d))result=submit(d,frame.width,frame.height);}
 catch(...){
  ++drawExceptions;
  result=suppressFallbackAfterException(drawMayHaveIssued)
      ?Result::Handled:Result::Unavailable;
 }
 const HRESULT restored=stageBlock->Apply();
 const HRESULT streamRestored=d->SetStreamSource(0,stream.p,offset,stride);
 if(FAILED(restored)||FAILED(streamRestored)||result==Result::RestoreFailed){
  ++stageRestoreFailed;fault.store(true,std::memory_order_release);
  disarm();handled=true;return false;
 }
 if(result!=Result::Handled){++stageUnavailable;return false;}
 attempted=true;handled=true;++stageSubmitted;++success;
 return true;
}
inline HRESULT WINAPI viewport(IDirect3DDevice9* d,const D3DVIEWPORT9* next){
 auto native=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,const D3DVIEWPORT9*)>(l4npresent::original(d,47));if(!native)return E_FAIL;
 if(next&&next->MinZ==0&&next->MaxZ>.001f&&next->MaxZ<=.12f&&armed.load(std::memory_order_acquire)==d&&renderThread.load()==GetCurrentThreadId()&&!attempted&&!busy&&!fault.load()){
  lifetime::Guard lease;if(lease){busy=true;try{candidate(d,*next);}catch(...){}busy=false;}
 }
 return native(d,next);
}
inline HRESULT WINAPI indexed(IDirect3DDevice9* d,D3DPRIMITIVETYPE type,INT base,UINT min,UINT vertices,UINT start,UINT count){
 auto native=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT)>(l4npresent::original(d,82));if(!native)return E_FAIL;
 auto hr=native(d,type,base,min,vertices,start,count);
 if(SUCCEEDED(hr)&&armed.load(std::memory_order_acquire)==d&&renderThread.load()==GetCurrentThreadId()&&!attempted&&!busy&&depth_calibration::sampling){lifetime::Guard lease;if(lease){try{depth_calibration::observe(d,width,height);}catch(...){}}}
 return hr;
}
inline bool arm(IDirect3DDevice9* d,Draw fn,bool z,bool stageInstalled=false){
 disarm();attempted=handled=false;if(!d||fault.load())return false;
 if(installed!=d){if(!l4npresent::patch(l4npresent::runtime(),d,47,reinterpret_cast<void*>(&viewport)))return false;installed=d;}
 if(blockOwner!=d){release();blockOwner=d;}
 if(!block&&(FAILED(d->CreateStateBlock(D3DSBT_ALL,&block))||!block))return false;
 if(!width||!height||!maxTargets){
  Ref<IDirect3DSurface9> back;D3DSURFACE_DESC desc{};D3DCAPS9 caps{};
  if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back.p))||!back.p||FAILED(back.p->GetDesc(&desc))||!desc.Width||!desc.Height||FAILED(d->GetDeviceCaps(&caps))||!caps.NumSimultaneousRTs)return false;
  width=desc.Width;height=desc.Height;maxTargets=std::min<unsigned>(caps.NumSimultaneousRTs,4);
 }
 draw=fn;occlusion=z;++frames;
 if(diagnosticInstalled!=d){if(!l4npresent::patch(l4npresent::runtime(),d,82,reinterpret_cast<void*>(&indexed)))return false;diagnosticInstalled=d;}
 const auto now=GetTickCount64();const auto& profile=depth_calibration::profile;
 const bool ready=profile.ready(now);
 const bool audit=frames%120==0||(ready&&now-profile.tick>5000&&frames%30==0);
 const bool sample=legacySamplingNeeded(stageInstalled,needsLegacySample)&&
                   (!ready||depth_calibration::forceSample||audit);
 depth_calibration::begin(sample);if(sample)++depth_calibration::sampledFrames;
 renderThread.store(GetCurrentThreadId());armed.store(d,std::memory_order_release);return true;
}
}
