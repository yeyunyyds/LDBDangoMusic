#pragma once
// Offline diagnostic. No broker ABI changes, retained GPU resources,
// GPU readback, depth writes or render target changes. Candidate only.
#include "depth_probe_d3d.hpp"
#include "source_camera.hpp"
#include "plugin_lifetime.hpp"
#include "present_broker/runtime.hpp"
#include <vector>
namespace dango::early_depth {
using depth_probe::Mode;
using depth_probe::Ref;
inline std::atomic<IDirect3DDevice9*> armed{nullptr};
inline std::atomic<DWORD> ownerThread{0};
inline std::atomic<bool> failedRestore{false};
struct State {
 Mode mode=Mode::Off; IDirect3DDevice9* device=nullptr;
 unsigned w=0,h=0,frames=0,events=0,candidates=0,attempts=0,successful=0,world=0,reported=0;
 bool done=false,busy=false,installed=false;
 unsigned fmt=0,depthfmt=0;float z=0;
 const char* reason="waiting";
 std::string label="A2 waiting for boundary";
};
inline thread_local State st;
inline void disarm(){armed.store(nullptr,std::memory_order_release);}
inline bool active(IDirect3DDevice9* d){
 return !failedRestore.load(std::memory_order_relaxed)&&armed.load(std::memory_order_acquire)==d&&ownerThread.load(std::memory_order_relaxed)==GetCurrentThreadId()&&!st.busy;
}
inline bool hdr(D3DFORMAT f){return f==D3DFMT_A16B16G16R16F||f==D3DFMT_A32B32G32R32F||f==D3DFMT_A2R10G10B10||f==D3DFMT_A2B10G10R10;}
inline bool full(const D3DVIEWPORT9& v){return v.X==0&&v.Y==0&&v.Width==st.w&&v.Height==st.h&&std::abs(v.MinZ)<.0001f&&std::abs(v.MaxZ-1.f)<.0001f;}
struct V {float x,y,z,rhw;DWORD color;};
inline void quad(std::vector<V>& out,const V (&v)[4]){
 constexpr unsigned order[]={0,1,2,2,1,3};for(auto i:order)out.push_back(v[i]);
}
inline void rect(std::vector<V>& out,float x,float y,float w,float h,float z,DWORD c){
 const V v[4]={{x,y,z,1,c},{x+w,y,z,1,c},{x,y+h,z,1,c},{x+w,y+h,z,1,c}};quad(out,v);
}
// Procedural world text independent of normal glyph atlas.
inline const unsigned* glyph(char c){
 static constexpr unsigned a[]={14,17,17,31,17,17,17},two[]={14,17,1,2,4,8,31},d[]={30,17,17,17,17,17,30},e[]={31,16,16,30,16,16,31},p[]={30,17,17,30,16,16,16},t[]={31,4,4,4,4,4,4},h[]={17,17,17,31,17,17,17};
 switch(c){case 'A':return a;case '2':return two;case 'D':return d;case 'E':return e;case 'P':return p;case 'T':return t;case 'H':return h;default:return nullptr;}
}
inline bool worldText(std::vector<V>& tested,std::vector<V>& reference){
 auto camera=std::atomic_load(&source_camera::snapshot);CameraPose pose;
 if(!camera||!usableCamera(*camera,GetTickCount64())||!cameraPose(*camera,pose))return false;
 auto f=normalize(Vec3{pose.forward.x,pose.forward.y,0});
 if(length(f)<.9f)return false;
 auto right=Vec3{f.y,-f.x,0};auto center=pose.eye+f*350.f+Vec3{0,0,-12};
 constexpr char text[]="A2 DEPTH";constexpr float cell=4.f;
 std::vector<V> tmp;tmp.reserve(1700);
 for(unsigned i=0;i<sizeof(text)-1;++i){auto rows=glyph(text[i]);if(!rows)continue;
  for(unsigned y=0;y<7;++y)for(unsigned x=0;x<5;++x)if(rows[y]&(1u<<(4-x))){
   V v[4]{};for(unsigned k=0;k<4;++k){
    float gx=(float(i*6+x)+((k&1)?1.f:0.f)-23.5f)*cell,gy=(3.5f-float(y)-((k&2)?1.f:0.f))*cell;
    wall::Vertex pv{};if(!wall::projectVertex(camera->worldToClip,center+right*gx+Vec3{0,0,gy},float(st.w),float(st.h),0,0,pv))return false;
    v[k]={pv.x-.5f,pv.y-.5f,pv.z,pv.rhw,0xffffffff};
   }quad(tmp,v);
  }
 }
 if(tmp.empty())return false;
 st.z=tmp[0].z;
 tested.insert(tested.end(),tmp.begin(),tmp.end());
 for(auto& v:tmp){v.y-=float(st.h)*.065f;v.color=0xffffb040;}
 reference.insert(reference.end(),tmp.begin(),tmp.end());return true;
}
inline bool submit(IDirect3DDevice9* dev,const std::vector<V>& v,bool z){
 return !v.empty()&&SUCCEEDED(dev->SetRenderState(D3DRS_ZENABLE,z?D3DZB_TRUE:D3DZB_FALSE))&&SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,UINT(v.size()/3),v.data(),sizeof(V)));
}
inline void candidate(IDirect3DDevice9* dev,bool requireHdr){
 if(st.done)return;
 ++st.candidates;
 lifetime::Guard lease;if(!lease)return;
 Ref<IDirect3DSurface9> rt,ds;D3DSURFACE_DESC td{},dd{};D3DVIEWPORT9 vp{};D3DCAPS9 caps{};
 if(FAILED(dev->GetViewport(&vp))||!full(vp)||FAILED(dev->GetRenderTarget(0,&rt.p))||!rt.p||FAILED(rt.p->GetDesc(&td))||FAILED(dev->GetDepthStencilSurface(&ds.p))||!ds.p||FAILED(ds.p->GetDesc(&dd))||FAILED(dev->GetDeviceCaps(&caps))){st.reason="missing full viewport/target/depth";return;}
 st.fmt=unsigned(td.Format);st.depthfmt=unsigned(dd.Format);
 if(requireHdr&&!hdr(td.Format)){st.reason="not HDR candidate";return;}
 if(td.Width!=st.w||td.Height!=st.h||!depth_probe::surfaceCompatible(td.Width,td.Height,dd.Width,dd.Height,td.MultiSampleType,dd.MultiSampleType,td.MultiSampleQuality,dd.MultiSampleQuality)){st.reason="size/sample mismatch";return;}
 for(unsigned i=1;i<std::min<unsigned>(caps.NumSimultaneousRTs,4);++i){Ref<IDirect3DSurface9> extra;auto hr=dev->GetRenderTarget(i,&extra.p);if(extra.p||(FAILED(hr)&&hr!=D3DERR_NOTFOUND)){st.reason="MRT or unknown MRT";return;}}
 st.done=true;++st.attempts;
 std::vector<V> tested,reference;tested.reserve(1800);reference.reserve(1800);
 const float width=float(st.w),height=float(st.h);
 for(unsigned i=0;i<3;++i){
  float x=width*(.34f+.11f*i),y=height*.58f;
  rect(tested,x,y,width*.10f,height*.015f,i==0?.95f:i==1?.99f:.999f,0xff48efff);
  rect(reference,x,y-height*.012f,width*.10f,height*.004f,0,0xffffb040);
 }
 const bool world=worldText(tested,reference);
 Ref<IDirect3DStateBlock9> block;Ref<IDirect3DVertexBuffer9> stream;UINT offset=0,stride=0;
 if(FAILED(dev->CreateStateBlock(D3DSBT_ALL,&block.p))||!block.p||FAILED(block.p->Capture())||FAILED(dev->GetStreamSource(0,&stream.p,&offset,&stride))){st.reason="state capture failed";return;}
 bool ok=true;
 auto check=[&](HRESULT h){if(FAILED(h))ok=false;};
 check(dev->SetVertexShader(nullptr));check(dev->SetPixelShader(nullptr));
 check(dev->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE));check(dev->SetTexture(0,nullptr));
 for(auto p: {std::pair<D3DRENDERSTATETYPE,DWORD>{D3DRS_ZWRITEENABLE,FALSE},{D3DRS_ZFUNC,D3DCMP_LESSEQUAL},{D3DRS_COLORWRITEENABLE,7},{D3DRS_ALPHABLENDENABLE,FALSE},{D3DRS_ALPHATESTENABLE,FALSE},{D3DRS_STENCILENABLE,FALSE},{D3DRS_SCISSORTESTENABLE,FALSE},{D3DRS_FOGENABLE,FALSE},{D3DRS_LIGHTING,FALSE},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_FILLMODE,D3DFILL_SOLID},{D3DRS_CLIPPLANEENABLE,0},{D3DRS_DEPTHBIAS,0},{D3DRS_SLOPESCALEDEPTHBIAS,0},{D3DRS_SRGBWRITEENABLE,FALSE}})check(dev->SetRenderState(p.first,p.second));
 check(dev->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2));check(dev->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE));
 check(dev->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2));check(dev->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE));
 check(dev->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));check(dev->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE));
 const bool drew=ok&&submit(dev,tested,true)&&submit(dev,reference,false);
 const auto restore=block.p->Apply();const auto restoreStream=dev->SetStreamSource(0,stream.p,offset,stride);
 if(FAILED(restore)||FAILED(restoreStream)){failedRestore=true;disarm();st.reason="RESTORE FAILED - disabled until restart";return;}
 if(drew){++st.successful;if(world)++st.world;st.reason=world?"early draw + world projected":"early draw; camera unavailable";}
 else st.reason="early draw failed (possibly outside BeginScene)";
}
struct Busy {Busy(){st.busy=true;}~Busy(){st.busy=false;}};
inline HRESULT WINAPI viewport(IDirect3DDevice9* d,const D3DVIEWPORT9* next){
 auto original=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,const D3DVIEWPORT9*)>(l4npresent::original(d,47));if(!original)return E_FAIL;
 if(active(d)&&st.mode==Mode::A2Viewport&&next&&!st.done&&next->MinZ==0&&next->MaxZ<=.12f&&next->MaxZ>.001f){
  Busy b;try{++st.events;D3DVIEWPORT9 old{};if(SUCCEEDED(d->GetViewport(&old))&&full(old)&&depth_probe::weaponBoundary(old.MinZ,old.MaxZ,next->MinZ,next->MaxZ))candidate(d,false);}catch(...){st.reason="diagnostic exception";}
 }
 return original(d,next);
}
inline HRESULT WINAPI target(IDirect3DDevice9* d,DWORD i,IDirect3DSurface9* next){
 auto original=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,DWORD,IDirect3DSurface9*)>(l4npresent::original(d,37));if(!original)return E_FAIL;
 if(active(d)&&st.mode==Mode::A2Target&&i==0&&next&&!st.done){
  Busy b;try{++st.events;Ref<IDirect3DSurface9> old;D3DSURFACE_DESC a{},n{};if(SUCCEEDED(d->GetRenderTarget(0,&old.p))&&old.p&&old.p!=next&&SUCCEEDED(old.p->GetDesc(&a))&&hdr(a.Format)&&SUCCEEDED(next->GetDesc(&n))&&(!hdr(n.Format)||n.Width!=a.Width||n.Height!=a.Height))candidate(d,true);}catch(...){st.reason="diagnostic exception";}
 }
 return original(d,i,next);
}
inline HRESULT WINAPI clear(IDirect3DDevice9* d,DWORD count,const D3DRECT* rects,DWORD flags,D3DCOLOR color,float z,DWORD stencil){
 auto original=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,DWORD,const D3DRECT*,DWORD,D3DCOLOR,float,DWORD)>(l4npresent::original(d,43));if(!original)return E_FAIL;
 if(active(d)&&st.mode==Mode::A2Clear&&!st.done&&(flags&D3DCLEAR_ZBUFFER)&&!(flags&D3DCLEAR_TARGET)){
  Busy b;try{++st.events;candidate(d,true);}catch(...){st.reason="diagnostic exception";}
 }
 return original(d,count,rects,flags,color,z,stencil);
}
inline bool install(IDirect3DDevice9* d){
 auto& r=l4npresent::runtime();
 return l4npresent::patch(r,d,47,reinterpret_cast<void*>(&viewport))&&l4npresent::patch(r,d,37,reinterpret_cast<void*>(&target))&&l4npresent::patch(r,d,43,reinterpret_cast<void*>(&clear));
}
inline const char* name(Mode m){return m==Mode::A2Viewport?"A2V pre-viewport":m==Mode::A2Target?"A2R pre-target":"A2C pre-depth-clear";}
inline std::string endFrame(){
 disarm();if(!depth_probe::early(st.mode))return {};
 if(failedRestore.load())st.reason="RESTORE FAILED - disabled until restart";
 st.label=std::string(name(st.mode))+" | "+st.reason;
 if(st.frames==1||st.frames%120==0||(st.successful&&!st.reported)){
  st.reported=st.successful;
  return st.label+" frames="+std::to_string(st.frames)+" events="+std::to_string(st.events)+" candidates="+std::to_string(st.candidates)+" attempts="+std::to_string(st.attempts)+" submitted="+std::to_string(st.successful)+" world="+std::to_string(st.world)+" rt="+std::to_string(st.fmt)+" depth="+std::to_string(st.depthfmt)+" world_z="+std::to_string(st.z);
 }
 return {};
}
inline void arm(IDirect3DDevice9* d,Mode mode){
 disarm();
 if(!depth_probe::early(mode)||!d){if(st.mode!=Mode::Off)st=State{};return;}
 if(st.mode!=mode||st.device!=d){st=State{};st.mode=mode;st.device=d;st.installed=install(d);}
 ++st.frames;st.done=false;st.reason="waiting for candidate";
 if(!st.installed||failedRestore.load()){st.reason=failedRestore.load()?"RESTORE FAILED - disabled until restart":"hook install failed";return;}
 Ref<IDirect3DSurface9> back;D3DSURFACE_DESC desc{};
 if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back.p))||!back.p||FAILED(back.p->GetDesc(&desc))){st.reason="no primary backbuffer";return;}
 st.w=desc.Width;st.h=desc.Height;
 ownerThread.store(GetCurrentThreadId(),std::memory_order_relaxed);armed.store(d,std::memory_order_release);
}
inline const std::string& label(){return st.label;}
}
