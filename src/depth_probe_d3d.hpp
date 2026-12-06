#pragma once
#include <d3d9.h>
#include <d3dcompiler.h>
#include "depth_probe_policy.hpp"
#include <string>
#include <cstring>
namespace dango::depth_probe {
inline constexpr D3DFORMAT intz=static_cast<D3DFORMAT>(MAKEFOURCC('I','N','T','Z'));
inline constexpr D3DFORMAT df24=static_cast<D3DFORMAT>(MAKEFOURCC('D','F','2','4'));
inline constexpr D3DFORMAT df16=static_cast<D3DFORMAT>(MAKEFOURCC('D','F','1','6'));
inline constexpr D3DFORMAT resz=static_cast<D3DFORMAT>(MAKEFOURCC('R','E','S','Z'));
template<class T> struct Ref {
 T* p=nullptr;
 ~Ref(){if(p)p->Release();}
 Ref()=default;Ref(const Ref&)=delete;Ref& operator=(const Ref&)=delete;
};
struct Resources {
 IDirect3DDevice9* owner=nullptr;IDirect3DTexture9* resolved=nullptr;IDirect3DPixelShader9* shader=nullptr;IDirect3DPixelShader9* alphaShader=nullptr;IDirect3DTexture9* alphaCopy=nullptr;D3DFORMAT alphaFormat=D3DFMT_UNKNOWN;unsigned aw=0,ah=0;
 unsigned w=0,h=0;bool capsKnown=false,intzSupported=false,df24Supported=false,reszSupported=false,shaderTried=false;
 void clear(){
  if(resolved)resolved->Release();if(shader)shader->Release();if(alphaShader)alphaShader->Release();if(alphaCopy)alphaCopy->Release();alphaShader=nullptr;alphaCopy=nullptr;aw=ah=0;alphaFormat=D3DFMT_UNKNOWN;
  resolved=nullptr;shader=nullptr;owner=nullptr;w=h=0;capsKnown=intzSupported=df24Supported=reszSupported=shaderTried=false;
 }
 void device(IDirect3DDevice9* d){if(owner!=d){clear();owner=d;}}
 void capabilities(IDirect3DDevice9* d){
  device(d);if(capsKnown)return;capsKnown=true;
  Ref<IDirect3D9> api;D3DDEVICE_CREATION_PARAMETERS cp{};D3DDISPLAYMODE display{};
  if(FAILED(d->GetDirect3D(&api.p))||!api.p||FAILED(d->GetCreationParameters(&cp))||FAILED(api.p->GetAdapterDisplayMode(cp.AdapterOrdinal,&display)))return;
  auto supported=[&](D3DFORMAT f,DWORD usage,D3DRESOURCETYPE type){return SUCCEEDED(api.p->CheckDeviceFormat(cp.AdapterOrdinal,cp.DeviceType,display.Format,usage,type,f));};
  intzSupported=supported(intz,D3DUSAGE_DEPTHSTENCIL,D3DRTYPE_TEXTURE);
  df24Supported=supported(df24,D3DUSAGE_DEPTHSTENCIL,D3DRTYPE_TEXTURE);
  reszSupported=supported(resz,D3DUSAGE_RENDERTARGET,D3DRTYPE_SURFACE);
 }
 bool pixelShader(IDirect3DDevice9* d,bool alpha=false){
  device(d);auto& selected=alpha?alphaShader:shader;if(selected)return true;
  if(!alpha&&shaderTried)return false;if(!alpha)shaderTried=true;
  HMODULE compiler=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(!compiler)return false;
  using Compile=decltype(&D3DCompile);
  auto compile=reinterpret_cast<Compile>(GetProcAddress(compiler,"D3DCompile"));
  const char* source=alpha?
   "sampler2D image : register(s0); float4 main(float2 uv : TEXCOORD0) : COLOR0 { float a=tex2D(image,uv).a; return float4(a,a,a,1); }":
   "sampler2D sceneDepth : register(s0); float4 main(float2 uv : TEXCOORD0) : COLOR0 { float d=tex2D(sceneDepth,uv).r; float g=saturate((1-d)*128); return float4(g,g,g,1); }";
  {
   Ref<ID3DBlob> code,error;
   if(compile&&SUCCEEDED(compile(source,std::strlen(source),"DangoDepthProbe",nullptr,nullptr,"main","ps_2_0",0,0,&code.p,&error.p))&&code.p)
    d->CreatePixelShader(static_cast<const DWORD*>(code.p->GetBufferPointer()),&selected);
  }
  FreeLibrary(compiler);return selected!=nullptr;
 }
 bool captureAlpha(IDirect3DDevice9* d,IDirect3DSurface9* source,const D3DSURFACE_DESC& desc){
  device(d);
  if(desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_A8B8G8R8&&desc.Format!=D3DFMT_A16B16G16R16F&&desc.Format!=D3DFMT_A32B32G32R32F&&desc.Format!=D3DFMT_A2R10G10B10&&desc.Format!=D3DFMT_A2B10G10R10)return false;
  if(alphaCopy&&(aw!=desc.Width||ah!=desc.Height||alphaFormat!=desc.Format)){alphaCopy->Release();alphaCopy=nullptr;}
  if(!alphaCopy){
   if(FAILED(d->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,desc.Format,D3DPOOL_DEFAULT,&alphaCopy,nullptr)))return false;
   aw=desc.Width;ah=desc.Height;alphaFormat=desc.Format;
  }
  Ref<IDirect3DSurface9> surface;
  return SUCCEEDED(alphaCopy->GetSurfaceLevel(0,&surface.p))&&surface.p&&SUCCEEDED(d->StretchRect(source,nullptr,surface.p,nullptr,D3DTEXF_NONE));
 }
 bool resolveTexture(IDirect3DDevice9* d,unsigned width,unsigned height){
  if(!intzSupported||!reszSupported)return false;
  if(resolved&&(w!=width||h!=height)){resolved->Release();resolved=nullptr;}
  if(!resolved){if(FAILED(d->CreateTexture(width,height,1,D3DUSAGE_DEPTHSTENCIL,intz,D3DPOOL_DEFAULT,&resolved,nullptr)))return false;w=width;h=height;}
  return resolved!=nullptr;
 }
};
inline bool sameObject(IUnknown* a,IUnknown* b){
 if(!a||!b)return false;if(a==b)return true;
 const GUID iid={0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
 Ref<IUnknown> x,y;
 return SUCCEEDED(a->QueryInterface(iid,reinterpret_cast<void**>(&x.p)))&&SUCCEEDED(b->QueryInterface(iid,reinterpret_cast<void**>(&y.p)))&&x.p&&x.p==y.p;
}
inline bool depthFormat(D3DFORMAT f){return f==intz||f==df24||f==df16;}
inline std::string description(const D3DSURFACE_DESC& d){return std::to_string(d.Width)+"x"+std::to_string(d.Height)+" fmt="+std::to_string(unsigned(d.Format))+" msaa="+std::to_string(unsigned(d.MultiSampleType))+" quality="+std::to_string(d.MultiSampleQuality);}
}
