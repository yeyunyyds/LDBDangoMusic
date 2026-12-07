#pragma once
#include "depth_calibration_policy.hpp"
#include <d3d9.h>
#include <vector>
#include <array>
#include <string>
namespace dango::depth_calibration {
struct Pair {
 IUnknown* rt=nullptr;IUnknown* ds=nullptr;Matrix4 matrix{};unsigned count=0;bool conflict=false;int reg=-1;
 void reset(){if(rt)rt->Release();if(ds)ds->Release();*this={};}
};
struct Shader {
 IDirect3DVertexShader9* shader=nullptr;int reg=-1;
 void reset(){if(shader)shader->Release();*this={};}
};
inline thread_local std::array<Pair,8> pairs{};
inline thread_local std::array<Shader,128> shaders{};
inline thread_local bool sampling=false,matched=false,ambiguous=false,verbose=false;
inline thread_local unsigned calls=0,named=0,eligible=0,overflow=0;
inline thread_local Matrix4 observed{};
inline thread_local int observedReg=-1;
inline thread_local uintptr_t rtIdentity=0,dsIdentity=0;
inline thread_local unsigned sameDraws=0;
inline thread_local std::string report;
inline thread_local ProjectionProfile profile;
inline thread_local bool forceSample=true;
inline thread_local uint64_t sampledFrames=0;
inline IUnknown* identity(IUnknown* p){IUnknown* out=nullptr;if(p)p->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&out));return out;}
inline void clearPairs(){for(auto& p:pairs)p.reset();sampling=false;}
inline void clear(){clearPairs();for(auto& s:shaders)s.reset();profile.reset();forceSample=true;}
inline void begin(bool enabled,bool detail=false){clearPairs();sampling=enabled;verbose=detail;matched=ambiguous=false;calls=named=eligible=overflow=sameDraws=0;observedReg=-1;rtIdentity=dsIdentity=0;report.clear();}
inline int shaderRegister(IDirect3DVertexShader9* vs){
 for(const auto& s:shaders)if(s.shader==vs)return s.reg;
 bool room=false;for(const auto& s:shaders)if(!s.shader){room=true;break;}if(!room)return -1;
 int reg=-1;UINT bytes=0;
 if(SUCCEEDED(vs->GetFunction(nullptr,&bytes))&&bytes>=12&&bytes<=65536&&bytes%4==0){
  std::vector<uint32_t> data(bytes/4);if(SUCCEEDED(vs->GetFunction(data.data(),&bytes)))reg=registerOf(data.data(),bytes/4);
 }
 for(auto& s:shaders)if(!s.shader){vs->AddRef();s.shader=vs;s.reg=reg;break;}
 return reg;
}
// Invoked for actual successful indexed draws only, at the diagnostic cadence.
// Capture actual state, not Set* history, to include state-block changes.
inline void observe(IDirect3DDevice9* dev,unsigned width,unsigned height){
 if(!sampling||calls>=2048)return;++calls;
 DWORD write=0,z=0;D3DVIEWPORT9 v{};
 if(FAILED(dev->GetViewport(&v))||v.X||v.Y||v.Width!=width||v.Height!=height||v.MinZ!=0||v.MaxZ!=1||
 FAILED(dev->GetRenderState(D3DRS_ZWRITEENABLE,&write))||!write||FAILED(dev->GetRenderState(D3DRS_ZENABLE,&z))||z!=D3DZB_TRUE)return;
 IDirect3DSurface9 *rt=nullptr,*ds=nullptr;IDirect3DVertexShader9* vs=nullptr;
 struct Cleanup{IDirect3DSurface9*& a;IDirect3DSurface9*& b;IDirect3DVertexShader9*& c;~Cleanup(){if(a)a->Release();if(b)b->Release();if(c)c->Release();}} cleanup{rt,ds,vs};
 D3DSURFACE_DESC a{},b{};
 if(FAILED(dev->GetRenderTarget(0,&rt))||!rt||FAILED(rt->GetDesc(&a))||a.Width!=width||a.Height!=height||a.Format!=D3DFMT_A16B16G16R16F||
 FAILED(dev->GetDepthStencilSurface(&ds))||!ds||FAILED(ds->GetDesc(&b))||b.Width!=width||b.Height!=height||
 a.MultiSampleType!=b.MultiSampleType||a.MultiSampleQuality!=b.MultiSampleQuality)return;
 ++eligible;
 if(FAILED(dev->GetVertexShader(&vs))||!vs)return;int reg=shaderRegister(vs);if(reg<0)return;
 Matrix4 m{};if(FAILED(dev->GetVertexShaderConstantF(reg,m.data(),4)))return;
 Matrix4 inv{};if(!inverse(m,inv))return;++named;
 IUnknown* x=identity(rt),*y=identity(ds);if(!x||!y){if(x)x->Release();if(y)y->Release();return;}
 Pair* slot=nullptr;for(auto& p:pairs)if(p.rt==x&&p.ds==y){slot=&p;break;}
 if(!slot)for(auto& p:pairs)if(!p.rt){slot=&p;p.rt=x;p.ds=y;x=y=nullptr;p.matrix=m;p.reg=reg;break;}
 if(x)x->Release();if(y)y->Release();
 if(!slot){++overflow;return;}
 if(slot->count&&!same(slot->matrix,m))slot->conflict=true;
 ++slot->count;
}
inline void boundary(IDirect3DSurface9* rt,IDirect3DSurface9* ds){
 IUnknown* x=identity(rt),*y=identity(ds);rtIdentity=reinterpret_cast<uintptr_t>(x);dsIdentity=reinterpret_cast<uintptr_t>(y);
 if(sampling)for(auto& p:pairs)if(x&&y&&p.rt==x&&p.ds==y){sameDraws=p.count;ambiguous=p.conflict;matched=p.count>0&&!p.conflict;observed=p.matrix;observedReg=p.reg;break;}
 if(x)x->Release();if(y)y->Release();
}
inline std::string describe(const GameCameraFrame& frame,const CameraPose& pose){
 if(!sampling||!verbose)return {};
 std::string s="DepthCal sample calls="+std::to_string(calls)+" eligible="+std::to_string(eligible)+" named="+std::to_string(named)+" samePair="+std::to_string(sameDraws)+" conflict="+std::to_string(ambiguous)+" overflow="+std::to_string(overflow)+" rt="+std::to_string(rtIdentity)+" ds="+std::to_string(dsIdentity);
 if(matched){
  auto a=compare(frame.worldToClip,observed,pose),b=compare(frame.worldToClip,transpose(observed),pose);
  s+=" reg="+std::to_string(observedReg)+" rowsN="+std::to_string(a.valid)+" rowsXY="+std::to_string(a.xy)+" rowsZ="+std::to_string(a.z)+" transposeN="+std::to_string(b.valid)+" transposeXY="+std::to_string(b.xy)+" transposeZ="+std::to_string(b.z);
  s+=" source=";for(float x:frame.worldToClip)s+=std::to_string(x)+",";
  s+=" shader=";for(float x:observed)s+=std::to_string(x)+",";
 }else s+=" matrix=UNVERIFIED";
 return s;
}
}
