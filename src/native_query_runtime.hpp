#pragma once
#include "source_camera.hpp"
#include "native_query_policy.hpp"
#include "source_query_stats.hpp"
#include <optional>
#include <array>
#include <utility>
namespace source_native_queries {
using namespace dango;
inline bool disabledBatch=false;
inline void* verifiedBatchObject=nullptr;
inline native_query::SpatialGate spatialGate;
inline uintptr_t base(){return reinterpret_cast<uintptr_t>(source_camera::engineModule);}
template<size_t N> bool signature(uint32_t rva,const uint8_t(&bytes)[N]){
 auto p=reinterpret_cast<const void*>(base()+rva);
 return base()&&source_camera::readable(p,N)&&!std::memcmp(p,bytes,N);
}
inline bool method(void** table,unsigned slot,uint32_t rva){
 return table&&source_camera::readable(table+slot,sizeof(void*))&&table[slot]==reinterpret_cast<void*>(base()+rva)&&source_camera::executable(table[slot]);
}
inline bool batchBinding(void* object){
 using namespace source_camera;
 if(!object||object!=reinterpret_cast<void*>(base()+0x42fa5c)||!readable(object,4))return false;
 auto table=*reinterpret_cast<void***>(object);
 if(table!=reinterpret_cast<void**>(base()+0x3874b4))return false;
 const uint8_t setup[]={0x55,0x8b,0xec,0x51,0x53,0x56,0x8b,0x75,0x10,0x57,0x8b,0xf9,0x89,0x7d,0xfc,0x85};
 const uint8_t batch[]={0x53,0x8b,0xdc,0x83,0xec,0x08,0x83,0xe4,0xf0,0x83,0xc4,0x04,0x55,0x8b,0x6b,0x04};
 const uint8_t alloc[]={0x68,0x48,0x05,0x00,0x00,0xe8,0x56,0x3c,0x03,0x00,0x83,0xc4,0x04,0x85,0xc0,0x74};
 const uint8_t freeCode[]={0x55,0x8b,0xec,0x8b,0x4d,0x08,0x85,0xc9,0x74,0x08,0x8b,0x01,0x8b,0x10,0x6a,0x01,0xff,0xd2,0x5d,0xc2,0x04,0x00};
 const uint8_t setupRet[]={0xc2,0x0c,0x00},batchRet[]={0xc2,0x14,0x00};
 return method(table,5,0x1797a0)&&method(table,7,0x177df0)&&method(table,8,0x17a280)&&method(table,19,0x17ada0)&&method(table,20,0x178000)&&
 signature(0x177df0,setup)&&signature(0x17a280,batch)&&signature(0x17ada0,alloc)&&signature(0x178000,freeCode)&&signature(0x177ed2,setupRet)&&signature(0x17a760,batchRet);
}
using Allocate=void*(__thiscall*)(void*);
using Release=void(__thiscall*)(void*,void*);
using Setup=void(__thiscall*)(void*,const Vec3&,const Vec3&,void*);
using Trace=void(__thiscall*)(void*,const trace::Ray&,void*,unsigned,void*,trace::Result*);
struct OwnedList {
 void* object=nullptr;void* list=nullptr;Release release=nullptr;
 explicit OwnedList(void* o):object(o){
  auto v=*reinterpret_cast<void***>(o);
  release=reinterpret_cast<Release>(v[20]);list=reinterpret_cast<Allocate>(v[19])(o);
 }
 void close(){if(list){release(object,list);list=nullptr;}}
 ~OwnedList(){close();}
 OwnedList(const OwnedList&)=delete;OwnedList& operator=(const OwnedList&)=delete;
};
// One lazy native list per bird planning callback, never retained across frames.
// First eight queries are direct; verify the first cached query for each mask
// and periodic additional samples. A mismatch disables batching for this process.
struct ActiveBatch {
 native_query::BatchRegion plan;
 std::optional<OwnedList> owned;
 void* object=nullptr;
 bool attempted=false;unsigned checkedMasks=0,eligibleQueries=0;
 ActiveBatch()=default;
 ActiveBatch(const ActiveBatch&)=delete;ActiveBatch& operator=(const ActiveBatch&)=delete;
 template<class Direct>
 bool query(void* o,Vec3 a,Vec3 b,float radius,const trace::Ray& ray,unsigned mask,void* filter,trace::Result& out,Direct direct){
  if(disabledBatch||!o||(object&&object!=o))return false;
  object=o;
  if(plan.seen<native_query::BatchRegion::warmup){plan.observe(a,b,radius);return false;}
  if(!plan.contains(a,b,radius))return false;
  if(!owned){
   if(attempted)return false;attempted=true;
   if(verifiedBatchObject!=o){
    if(!batchBinding(o)){disabledBatch=true;source_camera::log("Native batch active: profile rejected; using direct trace");return false;}
    verifiedBatchObject=o;
   }
   owned.emplace(o);
   if(!owned->list){disabledBatch=true;source_camera::log("Native batch active: allocation failed; using direct trace");return false;}
   auto v=*reinterpret_cast<void***>(o);
   reinterpret_cast<Setup>(v[7])(o,plan.region.lo,plan.region.hi,owned->list);
   if(auto* stats=query_stats::active)++stats->batchSetups;
  }
  trace::GuardedResult candidate;
  auto v=*reinterpret_cast<void***>(o);
  reinterpret_cast<Trace>(v[8])(o,ray,owned->list,mask,filter,&candidate.result);
  if(auto* stats=query_stats::active)++stats->batchQueries;
  if(!candidate.intact()||!(radius>0?trace::validHull(candidate.result,a,b,radius):trace::valid(candidate.result,a,b))){
   disabledBatch=true;source_camera::log("Native batch active: invalid result; using direct trace");return false;
  }
  const unsigned maskBit=mask==trace::opticalMask?2u:1u;
  const bool verify=!(checkedMasks&maskBit)||(++eligibleQueries%32u)==0;
  if(verify){
   checkedMasks|=maskBit;trace::Result reference;
   if(auto* stats=query_stats::active)++stats->batchChecks;
   if(!direct(reference)){disabledBatch=true;source_camera::log("Native batch active: direct validation failed");return false;}
   if(!query_experiment::equivalent(reference,candidate.result)){
    disabledBatch=true;source_camera::log("Native batch active: result mismatch; using direct trace");
   }
   out=reference;return true;
  }
  out=candidate.result;
  if(auto* stats=query_stats::active)++stats->batchUsed;
  return true;
 }
};
inline thread_local ActiveBatch* activeBatch=nullptr;
struct BatchScope {
 ActiveBatch batch;ActiveBatch* previous;
 BatchScope():previous(activeBatch){activeBatch=&batch;}
 ~BatchScope(){activeBatch=previous;}
 BatchScope(const BatchScope&)=delete;BatchScope& operator=(const BatchScope&)=delete;
};
struct SpatialCollector {
 void** methods=nullptr;
 std::array<uint32_t,4096> addresses{};unsigned count=0;bool overflow=false;
};
inline int __fastcall collect(void* self,void*,void* entity){
 auto& c=*static_cast<SpatialCollector*>(self);
 if(c.count>=c.addresses.size()){c.overflow=true;return 1;}
 c.addresses[c.count++]=uint32_t(reinterpret_cast<uintptr_t>(entity));return 0;
}
inline void* partition(){
 using namespace source_camera;
 if(!engineModule||!matchesImage(engineModule,EngineTimestamp,EngineImageSize,"spatial engine.dll"))return nullptr;
 using Factory=void*(__cdecl*)(const char*,int*);
 auto f=reinterpret_cast<Factory>(GetProcAddress(engineModule,"CreateInterface"));if(!f)return nullptr;
 auto o=f("SpatialPartition001",nullptr);
 if(o!=reinterpret_cast<void*>(base()+0x6b6348)||!readable(o,4))return nullptr;
 auto table=*reinterpret_cast<void***>(o);
 const uint8_t entry[]={0x55,0x8b,0xec,0x83,0xec,0x08,0x53,0x56,0x8b,0xf1};
 const uint8_t ret[]={0xc2,0x14,0x00};
 if(table!=reinterpret_cast<void**>(base()+0x396a24)||!method(table,13,0x1ee320)||!signature(0x1ee320,entry)||!signature(0x1ee3e1,ret))return nullptr;
 return o;
}
// Addresses are only matched to the current raw network entity entries.
// Never dereference native callback pointers or infer a serial from an address.
inline bool spatialCollect(Vec3 center,SpatialCollector& collector){
 if(spatialGate.disabled||!wall::finite(center))return false;
 static void* verifiedPartition=nullptr;
 auto o=verifiedPartition;
 if(!o){o=partition();if(!o){spatialGate.disabled=true;source_camera::log("Native spatial active: profile rejected; using full scan");return false;}verifiedPartition=o;}
 void* methods[]={reinterpret_cast<void*>(&collect)};collector.methods=methods;
 const Vec3 extent{1440,1440,1440},lo=center-extent,hi=center+extent;
 using Enumerate=void(__thiscall*)(void*,int,const Vec3&,const Vec3&,bool,void*);
 auto v=*reinterpret_cast<void***>(o);
 reinterpret_cast<Enumerate>(v[13])(o,0x80,lo,hi,false,&collector);
 collector.methods=nullptr;
 if(collector.overflow){spatialGate.disabled=true;source_camera::log("Native spatial active: overflow; using full scan");return false;}
 std::sort(collector.addresses.begin(),collector.addresses.begin()+collector.count);
 if(auto* stats=query_stats::active){++stats->spatialQueries;stats->spatialObjects+=collector.count;}
 return true;
}
inline bool spatialContains(const SpatialCollector& c,uint32_t address){
 return std::binary_search(c.addresses.begin(),c.addresses.begin()+c.count,address);
}
}
