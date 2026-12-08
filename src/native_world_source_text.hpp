#pragma once
// Experimental Source-native UnlitGeneric procedural texture + IMesh backend.
// Strict binary fingerprints, bounded allocations and F7-only access.
// The native world stage validates materialsystem/profile before entry.
#include "native_world_mesh_policy.hpp"
#include "source_camera.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace dango::native_text {
using namespace source_camera;
using namespace dango::native_world;
inline constexpr uintptr_t keyNew=0x3d5120,keyCtor=0x3d51a0,keyString=0x3d5f40,keyInt=0x3d6040;
inline constexpr uintptr_t materialTable=0x9c824,createTextureFn=0xc3e0,createMaterialFn=0xc410,contextFn=0xd960;
inline constexpr uintptr_t contextDirectTable=0x9eb6c,contextQueueTable=0x9bf9c;
inline constexpr uintptr_t bindDirectFn=0x2c140,bindQueueFn=0x27500;
inline constexpr uintptr_t meshDirectFn=0x2afc0,meshQueueFn=0x23f20;
inline constexpr uintptr_t releaseContextFn=0x150e0;
inline constexpr uintptr_t beginDirectFn=0x2ae60,endDirectFn=0x29300,beginQueueFn=0x275f0,endQueueFn=0x27660;
inline constexpr unsigned createTextureSlot=79,createMaterialSlot=70,contextSlot=96;
inline constexpr unsigned bindSlot=9,getMeshSlot=58,setPrimitiveSlot=11,lockMeshSlot=18,unlockMeshSlot=21,drawMeshSlot=13;
inline constexpr unsigned textureSetRegenSlot=12,textureDownloadSlot=13,textureMapWidthSlot=1,textureMapHeightSlot=2;
inline constexpr unsigned materialNameSlot=0,materialReleaseSlot=13,textureReleaseSlot=11;
struct MeshDesc {
 int positionSize=0,boneWeightSize=0,boneIndexSize=0,normalSize=0,colorSize=0,specularSize=0,uvSize[8]{};
 int tangentSSize=0,tangentTSize=0,wrinkleSize=0,userSize=0,actualSize=0,compression=0,boneWeights=0;
 float *position=nullptr,*boneWeight=nullptr;uint8_t *boneIndex=nullptr;
 float *normal=nullptr;uint8_t *color=nullptr,*specular=nullptr;
 float *uv[8]{},*tangentS=nullptr,*tangentT=nullptr,*wrinkle=nullptr,*user=nullptr;
 int firstVertex=0;unsigned vertexOffset=0;
 uint16_t* indices=nullptr;unsigned indexOffset=0,firstIndex=0,indexSize=0;
};
#if defined(_WIN32) && !defined(_WIN64)
static_assert(sizeof(MeshDesc)==180&&offsetof(MeshDesc,position)==84&&offsetof(MeshDesc,color)==100&&offsetof(MeshDesc,indices)==164,"Source MeshDesc x86 ABI mismatch");
#endif
using KVAlloc=void*(__cdecl*)(unsigned);
using KVCtor=void*(__thiscall*)(void*,const char*,void*,bool);
using KVString=void(__thiscall*)(void*,const char*,const char*);
using KVInt=void(__thiscall*)(void*,const char*,int);
using CreateTex=void*(__thiscall*)(void*,const char*,const char*,int,int,int,int);
using CreateMat=void*(__thiscall*)(void*,const char*,void*);
using Context=void*(__thiscall*)(void*);
using ReleaseContext=int(__thiscall*)(void*);
using RenderPhase=void(__thiscall*)(void*);
using Bind=void(__thiscall*)(void*,void*,void*);
using GetMesh=void*(__thiscall*)(void*,bool,void*,void*,void*);
using Prim=void(__thiscall*)(void*,int);
using Lock=void(__thiscall*)(void*,int,int,MeshDesc&);
using Unlock=void(__thiscall*)(void*,int,int,MeshDesc&);
using Draw=void(__thiscall*)(void*,int,int);
using SetRegen=void(__thiscall*)(void*,void*);
using Download=void(__thiscall*)(void*,void*,int);
using Release=void(__thiscall*)(void*);
using Name=const char*(__thiscall*)(void*);
using Dimension=int(__thiscall*)(void*);
inline std::atomic<uint64_t> texturedQuads{0},texturedBatches{0},uploads{0},regenCalls{0},failures{0},queueDraws{0},queueDeferred{0};
inline std::atomic<int> lastFailure{-1};
inline std::atomic<bool> fatalRefusal{false};
inline void fail(int code,const char* reason){
 if(code>=2)fatalRefusal=true;
 ++failures;
 if(lastFailure.exchange(code)!=code)log(std::string("NativeText N4-C refused[")+std::to_string(code)+"]: "+reason);
}
inline bool signature(const void* addr,const unsigned char* bytes,size_t n){
 return readable(addr,n)&&std::memcmp(addr,bytes,n)==0;
}
inline bool writable(const void* ptr,size_t bytes){
 MEMORY_BASIC_INFORMATION info{};if(!ptr||!VirtualQuery(ptr,&info,sizeof(info))||info.State!=MEM_COMMIT)return false;
 if(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))return false;
 if(!(info.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_WRITECOPY)))return false;
 return uintptr_t(ptr)+bytes<=uintptr_t(info.BaseAddress)+info.RegionSize;
}
// N4-C.2: Experimental, narrowly scoped L4N vtable compatibility path.
inline bool l4nTextureHook=false,l4nMaterialHook=false;
inline std::string profileIssue(uintptr_t client,uintptr_t material,void* materialObject){
 // Report the first *exact* failing contract; do not bypass any check.
 // Disk SHA256-confirmed client(6).dll/materialsystem.dll pass all these
 // signatures and slots. An in-game mismatch needs live classification.
 if(!client||!material)return "PE base missing (client/materialsystem)";
 static constexpr unsigned char alloc[]={0x55,0x8b,0xec,0xff,0x15};
 static constexpr unsigned char ctor[]={0x55,0x8b,0xec,0x8a,0x55,0x10};
 static constexpr unsigned char str[]={0x55,0x8b,0xec,0x8b,0x45,0x08,0x56};
 static constexpr unsigned char integer[]={0x55,0x8b,0xec,0x8b,0x45,0x08,0x6a,0x01};
 static constexpr unsigned char tex[]={0x55,0x8b,0xec,0x8b,0x55,0x1c};
 static constexpr unsigned char mat[]={0x55,0x8b,0xec,0x8b,0x45,0x0c};
 struct Pattern{const char* name;uintptr_t base;uintptr_t rva;const unsigned char* bytes;size_t size;};
 const Pattern checks[]={
  {"KeyValues allocator",client,keyNew,alloc,sizeof(alloc)},
  {"KeyValues constructor",client,keyCtor,ctor,sizeof(ctor)},
  {"KeyValues SetString",client,keyString,str,sizeof(str)},
  {"KeyValues SetInt",client,keyInt,integer,sizeof(integer)},
  {"Source CreateProceduralTexture",material,createTextureFn,tex,sizeof(tex)},
  {"Source CreateMaterial",material,createMaterialFn,mat,sizeof(mat)}
 };
 for(const auto& check:checks){
  const void* address=reinterpret_cast<const void*>(check.base+check.rva);
  if(!readable(address,check.size))return std::string(check.name)+" entry unreadable";
  if(std::memcmp(address,check.bytes,check.size)!=0){
   // Log opcode bytes, never raw ASLR addresses.
   const auto* data=static_cast<const unsigned char*>(address);
   char observed[96]{},expected[96]{};
   size_t pos=0,other=0;
   for(size_t k=0;k<check.size;++k){
    pos+=size_t(std::snprintf(observed+pos,sizeof(observed)-pos,"%02x",data[k]));
    other+=size_t(std::snprintf(expected+other,sizeof(expected)-other,"%02x",check.bytes[k]));
   }
   return std::string(check.name)+" entry modified: expected="+expected+" observed="+observed+
    " (possible runtime detour; native calls refused)";
  }
 }
 if(!readable(materialObject,sizeof(void*)))return "CMaterialSystem object missing/unreadable";
 auto table=*reinterpret_cast<void***>(materialObject);
 if(!readable(table,(contextSlot+1)*sizeof(void*)))return "CMaterialSystem vtable unreadable";
 if(uintptr_t(table)!=material+materialTable)return "CMaterialSystem vtable differs from uploaded DLL";
 struct Slot{unsigned index;uintptr_t rva;const char* name;};
 const Slot methods[]={{createTextureSlot,createTextureFn,"CreateProceduralTexture"},
                       {createMaterialSlot,createMaterialFn,"CreateMaterial"},
                       {contextSlot,contextFn,"GetRenderContext"}};
 bool hookedTexture=false,hookedMaterial=false;
 auto l4n=GetModuleHandleW(L"left4neko.dll");
 for(const auto& method:methods){
  const void* actual=table[method.index];
  const uintptr_t expected=material+method.rva;
  if(uintptr_t(actual)==expected)continue;
  // Only the two observed L4N-owned slots are eligible for this experiment.
  // GetRenderContext[96], the exact table, and all binary fingerprints stay strict.
  const bool known=method.index==createTextureSlot||method.index==createMaterialSlot;
  if(known&&l4n&&owns(actual,l4n)&&executable(actual)&&
     executable(reinterpret_cast<const void*>(expected))){
   if(method.index==createTextureSlot)hookedTexture=true;
   if(method.index==createMaterialSlot)hookedMaterial=true;
   continue;
  }
  std::string owner=targetOwner(actual);
  return std::string("CMaterialSystem::")+method.name+" vtable slot "+
   std::to_string(method.index)+" differs; owner="+owner+" (native calls refused)";
 }
 l4nTextureHook=hookedTexture;l4nMaterialHook=hookedMaterial;
 if(hookedTexture||hookedMaterial)
  log("NativeText N4-C.3: verified L4N ownership of create slots 79="+
      std::to_string(hookedTexture?1:0)+" 70="+std::to_string(hookedMaterial?1:0)+
      "; using existing virtual dispatch (experimental)");
 return {};
}
struct Regenerator {
 virtual void RegenerateTextureBits(void*,void* vtf,void*){
  auto snapshot=std::atomic_load_explicit(&pixels,std::memory_order_acquire);
  if(!active.load()||!snapshot||snapshot->size()!=1024u*1024u||!readable(vtf,sizeof(void*)))return;
  auto vt=*reinterpret_cast<void***>(vtf);
  // IVTFTexture from vtf.h: Width[13], Height[14], Format[19],
  // ImageData()[36]. Validate dimensions and BGRA8888 before writing.
  if(!readable(vt,37*sizeof(void*))||!executable(vt[13])||!executable(vt[14])||!executable(vt[19])||!executable(vt[36]))return;
  auto w=reinterpret_cast<Dimension>(vt[13])(vtf);
  auto h=reinterpret_cast<Dimension>(vt[14])(vtf);
  auto fmt=reinterpret_cast<Dimension>(vt[19])(vtf);
  if(w!=1024||h!=1024||fmt!=12)return;
  auto ptr=reinterpret_cast<void*(__thiscall*)(void*)>(vt[36])(vtf);
  if(!writable(ptr,snapshot->size()*sizeof(uint32_t)))return;
  std::memcpy(ptr,snapshot->data(),snapshot->size()*sizeof(uint32_t));
  ++regenCalls;
 }
 virtual void Release(){active.store(false,std::memory_order_release);}
 std::shared_ptr<const std::vector<uint32_t>> pixels;
 std::atomic<bool> active{false};
 void update(const std::vector<uint32_t>& argb){
  auto next=std::make_shared<const std::vector<uint32_t>>(argb);
  std::atomic_store_explicit(&pixels,std::move(next),std::memory_order_release);
  active=true;
 }
};
struct GpuPage{
 Regenerator regen;void* texture=nullptr;void* material=nullptr;std::string name,matName;bool initialized=false;
};
inline AtlasLayoutCache atlas;
inline std::vector<std::unique_ptr<GpuPage>> gpuPages;
inline bool refused=false;

inline bool validated=false;
inline uintptr_t clientBase=0,materialBase=0;inline void* materialSystem=nullptr;
inline bool initialize(uintptr_t client,uintptr_t material,void* nativeMaterial){
 if(refused||fatalRefusal.load())return false;
 if(validated)return client==clientBase&&material==materialBase&&nativeMaterial==materialSystem;
 const auto issue=profileIssue(client,material,nativeMaterial);
 if(!issue.empty()){refused=true;fail(1,issue.c_str());return false;}
 validated=true;clientBase=client;materialBase=material;materialSystem=nativeMaterial;
 log("NativeText N4-C: verified Source KeyValues, CreateMaterial, CreateProceduralTexture and render contexts");
 return true;
}
inline bool checkTextureObject(void* obj){
 if(!readable(obj,sizeof(void*)))return false;
 auto vt=*reinterpret_cast<void***>(obj);
 return readable(vt,(textureDownloadSlot+1)*sizeof(void*))&&executable(vt[textureSetRegenSlot])&&executable(vt[textureDownloadSlot])&&executable(vt[textureMapWidthSlot])&&executable(vt[textureMapHeightSlot]);
}
inline bool createPage(unsigned n){
 if(n>=AtlasLayoutCache::maxPages||n>=atlas.pages.size())return false;
 while(gpuPages.size()<=n)gpuPages.push_back(std::make_unique<GpuPage>());
 auto& page=*gpuPages[n];if(page.initialized)return true;
 page.name="dangomusic/native_world_"+std::to_string(GetCurrentProcessId())+"_"+std::to_string(n);
 page.matName="dangomusic/native_material_"+std::to_string(GetCurrentProcessId())+"_"+std::to_string(n);
 auto makeTexture=reinterpret_cast<CreateTex>(materialBase+createTextureFn);
 if(l4nTextureHook){
  // Re-check the exact vtable owner before invoking any third-party wrapper.
  auto vt=*reinterpret_cast<void***>(materialSystem);
  auto l4n=GetModuleHandleW(L"left4neko.dll");
  if(!readable(vt,(createTextureSlot+1)*sizeof(void*))||!l4n||
     !owns(vt[createTextureSlot],l4n)||!executable(vt[createTextureSlot])){
   fail(2,"L4N texture virtual slot changed since validation");return false;
  }
  makeTexture=reinterpret_cast<CreateTex>(vt[createTextureSlot]);
 }
 constexpr int flags=0x4|0x8|0x100|0x800|0x2000|0x40000;
 page.texture=makeTexture(materialSystem,page.name.c_str(),"Other",1024,1024,12,flags);
 if(!checkTextureObject(page.texture)){fail(2,"CreateProceduralTexture returned an incompatible ITexture");return false;}
 auto vt=*reinterpret_cast<void***>(page.texture);
 if(reinterpret_cast<Dimension>(vt[textureMapWidthSlot])(page.texture)!=1024||
    reinterpret_cast<Dimension>(vt[textureMapHeightSlot])(page.texture)!=1024){fail(3,"Source texture dimensions mismatch");return false;}
 page.regen.update(atlas.pages[n]->argb);
 reinterpret_cast<SetRegen>(vt[textureSetRegenSlot])(page.texture,&page.regen);
 auto alloc=reinterpret_cast<KVAlloc>(clientBase+keyNew);
 void* kv=alloc(0x2c);if(!kv){fail(4,"KeyValues allocation failed");return false;}
 reinterpret_cast<KVCtor>(clientBase+keyCtor)(kv,"UnlitGeneric",nullptr,false);
 auto setString=reinterpret_cast<KVString>(clientBase+keyString);
 auto setInt=reinterpret_cast<KVInt>(clientBase+keyInt);
 setString(kv,"$basetexture",page.name.c_str());
 setInt(kv,"$vertexcolor",1);setInt(kv,"$vertexalpha",1);
 setInt(kv,"$translucent",1);setInt(kv,"$nocull",1);
 setInt(kv,"$ignorez",0);setInt(kv,"$nolod",1);
 auto makeMaterial=reinterpret_cast<CreateMat>(materialBase+createMaterialFn);
 if(l4nMaterialHook){
  auto vt=*reinterpret_cast<void***>(materialSystem);
  auto l4n=GetModuleHandleW(L"left4neko.dll");
  if(!readable(vt,(createMaterialSlot+1)*sizeof(void*))||!l4n||
     !owns(vt[createMaterialSlot],l4n)||!executable(vt[createMaterialSlot])){
   fail(5,"L4N material virtual slot changed since validation");return false;
  }
  makeMaterial=reinterpret_cast<CreateMat>(vt[createMaterialSlot]);
 }
 page.material=makeMaterial(materialSystem,page.matName.c_str(),kv);
 if(!readable(page.material,sizeof(void*))){fail(5,"CreateMaterial returned null");return false;}
 auto mv=*reinterpret_cast<void***>(page.material);
 if(!readable(mv,(materialReleaseSlot+1)*sizeof(void*))||!executable(mv[materialNameSlot])||!executable(mv[materialReleaseSlot])){
  fail(6,"Source material vtable unavailable");return false;
 }
 auto reported=reinterpret_cast<Name>(mv[materialNameSlot])(page.material);
 if(!readable(reported,1)||page.matName!=reported){fail(7,"Source material name does not match created handle");return false;}
 page.initialized=true;atlas.dirty[n]=true;
 log("NativeText N4-C: Source procedural page "+std::to_string(n)+" created");
 return true;
}
inline bool publishDirty(bool queued){
 for(size_t i=0;i<atlas.pages.size();++i){
  if(!atlas.dirty[i])continue;
  if(queued){++queueDeferred;return false;}
  if(!createPage(unsigned(i)))return false;
  auto& page=*gpuPages[i];
  page.regen.update(atlas.pages[i]->argb);
  auto vt=*reinterpret_cast<void***>(page.texture);
  reinterpret_cast<Download>(vt[textureDownloadSlot])(page.texture,nullptr,0);
  atlas.dirty[i]=false;++uploads;
 }
 return true;
}
inline void release(){
 for(auto& ptr:gpuPages){
  if(!ptr)continue;
  auto& page=*ptr;page.regen.active=false;
  if(checkTextureObject(page.texture)){
   auto vt=*reinterpret_cast<void***>(page.texture);
   reinterpret_cast<SetRegen>(vt[textureSetRegenSlot])(page.texture,nullptr);
  }
  if(readable(page.material,sizeof(void*))){
   auto vt=*reinterpret_cast<void***>(page.material);
   if(readable(vt,(materialReleaseSlot+1)*sizeof(void*))&&executable(vt[materialReleaseSlot]))
    reinterpret_cast<Release>(vt[materialReleaseSlot])(page.material);
  }
  if(checkTextureObject(page.texture)){
   auto vt=*reinterpret_cast<void***>(page.texture);
   if(readable(vt,(textureReleaseSlot+1)*sizeof(void*))&&executable(vt[textureReleaseSlot]))
    reinterpret_cast<Release>(vt[textureReleaseSlot])(page.texture);
  }
 }
 gpuPages.clear();atlas.reset();refused=validated=l4nTextureHook=l4nMaterialHook=false;fatalRefusal=false;clientBase=materialBase=0;materialSystem=nullptr;lastFailure=-1;
}
inline bool meshBatch(void* ctx,bool queued,unsigned pageIndex,const std::vector<TextQuad>& quads,size_t first,size_t count){
 if(!count||pageIndex>=gpuPages.size()||!gpuPages[pageIndex]||!gpuPages[pageIndex]->initialized||count>64)return false;
 auto vt=*reinterpret_cast<void***>(ctx);
 const auto m=materialBase;
 if(!readable(vt,(getMeshSlot+1)*sizeof(void*))||
   uintptr_t(vt[bindSlot])!=m+(queued?bindQueueFn:bindDirectFn)||
   uintptr_t(vt[getMeshSlot])!=m+(queued?meshQueueFn:meshDirectFn)){fail(8,"IMatRenderContext Bind/GetDynamicMesh ABI mismatch");return false;}
 reinterpret_cast<Bind>(vt[bindSlot])(ctx,gpuPages[pageIndex]->material,nullptr);
 auto mesh=reinterpret_cast<GetMesh>(vt[getMeshSlot])(ctx,true,nullptr,nullptr,nullptr);
 if(!readable(mesh,sizeof(void*))){fail(9,"GetDynamicMesh returned null");return false;}
 auto methods=*reinterpret_cast<void***>(mesh);
 if(!readable(methods,(unlockMeshSlot+1)*sizeof(void*))||
    !executable(methods[setPrimitiveSlot])||!executable(methods[lockMeshSlot])||
    !executable(methods[unlockMeshSlot])||!executable(methods[drawMeshSlot])){fail(10,"IMesh virtual methods unreadable");return false;}
 reinterpret_cast<Prim>(methods[setPrimitiveSlot])(mesh,2); // MATERIAL_TRIANGLES
 const int nv=int(count*4),ni=int(count*6);
 MeshDesc desc{};reinterpret_cast<Lock>(methods[lockMeshSlot])(mesh,nv,ni,desc);
 const bool valid=desc.position&&desc.color&&desc.uv[0]&&desc.indices&&
   desc.actualSize>=24&&desc.actualSize<=256&&
   desc.positionSize==desc.actualSize&&desc.colorSize==desc.actualSize&&desc.uvSize[0]==desc.actualSize&&
   desc.indexSize!=0&&desc.firstVertex>=0&&uint64_t(desc.firstVertex)+unsigned(nv)<=65535&&
   writable(desc.position,size_t(nv)*desc.positionSize)&&
   writable(desc.color,size_t(nv)*desc.colorSize)&&writable(desc.uv[0],size_t(nv)*desc.uvSize[0])&&
   writable(desc.indices,size_t(ni)*sizeof(uint16_t));
 if(!valid){
  reinterpret_cast<Unlock>(methods[unlockMeshSlot])(mesh,0,0,desc);
  fail(11,"IMesh descriptor missing writable position/UV/color/index streams");
  return false;
 }
 for(size_t q=0;q<count;++q){
  const auto& quad=quads[first+q];
  for(size_t k=0;k<4;++k){
   const size_t i=q*4+k;const auto& v=quad.vertices[k];
   auto pos=reinterpret_cast<uint8_t*>(desc.position)+i*desc.positionSize;
   auto color=reinterpret_cast<uint8_t*>(desc.color)+i*desc.colorSize;
   auto uv=reinterpret_cast<uint8_t*>(desc.uv[0])+i*desc.uvSize[0];
   std::memcpy(pos,&v.position,sizeof(v.position));
   std::memcpy(color,&v.argb,sizeof(v.argb));
   const float coords[2]={v.u,v.v};std::memcpy(uv,coords,sizeof(coords));
  }
  writeQuadIndices(desc.indices,unsigned(q),uint16_t(desc.firstVertex));
 }
 reinterpret_cast<Unlock>(methods[unlockMeshSlot])(mesh,nv,ni,desc);
 reinterpret_cast<Draw>(methods[drawMeshSlot])(mesh,-1,0);
 ++texturedBatches;texturedQuads+=count;
 if(queued)++queueDraws;
 return true;
}
inline bool draw(const std::vector<TextQuad>& geometry,bool queued){
 if(geometry.empty())return true;
 if(!publishDirty(queued))return false;
 if(!validated||!materialSystem)return false;
 auto materialVT=*reinterpret_cast<void***>(materialSystem);
 auto ctx=reinterpret_cast<Context>(materialVT[contextSlot])(materialSystem);
 if(!readable(ctx,sizeof(void*))){fail(12,"No Source IMatRenderContext");return false;}
 auto vt=*reinterpret_cast<void***>(ctx);
 const bool good=readable(vt,(getMeshSlot+1)*sizeof(void*))&&
  uintptr_t(vt)==materialBase+(queued?contextQueueTable:contextDirectTable)&&
  uintptr_t(vt[1])==materialBase+releaseContextFn&&
  uintptr_t(vt[2])==materialBase+(queued?beginQueueFn:beginDirectFn)&&
  uintptr_t(vt[3])==materialBase+(queued?endQueueFn:endDirectFn);
 if(!good){
  if(readable(vt,2*sizeof(void*))&&uintptr_t(vt[1])==materialBase+releaseContextFn)
   reinterpret_cast<ReleaseContext>(vt[1])(ctx);
  fail(13,"Context or BeginRender/EndRender ABI changed");
  return false;
 }
 reinterpret_cast<RenderPhase>(vt[2])(ctx);
 struct Ref{void* ctx;~Ref(){auto vt=*reinterpret_cast<void***>(ctx);
  reinterpret_cast<RenderPhase>(vt[3])(ctx);
  reinterpret_cast<ReleaseContext>(vt[1])(ctx);}} scoped{ctx};
 size_t begin=0;
 while(begin<geometry.size()){
  const unsigned page=geometry[begin].page;
  size_t end=begin+1;while(end<geometry.size()&&geometry[end].page==page)++end;
  if(!meshBatch(ctx,queued,page,geometry,begin,end-begin))return false;
  begin=end;
 }
 return true;
}
}
