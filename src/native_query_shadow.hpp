#pragma once
#ifndef DANGO_NATIVE_QUERY_SHADOW
#define DANGO_NATIVE_QUERY_SHADOW 0
#endif
#if DANGO_NATIVE_QUERY_SHADOW
#include "source_camera.hpp"
#include "source_query_experiments.hpp"
#include <array>
#include <chrono>
#include <utility>
namespace source_native_queries {
using namespace dango;
using Clock=std::chrono::steady_clock;
inline double micros(Clock::time_point t){return std::chrono::duration<double,std::micro>(Clock::now()-t).count();}
inline bool disabledBatch=false,disabledSpatial=false;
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
struct Sample {void* object=nullptr;Vec3 a{},b{};float radius=0;unsigned mask=0;int kind=0;trace::Result result{};double directUs=0;};
struct BatchCapture {
 std::array<Sample,16> samples{};unsigned count=0;
 void record(void* o,Vec3 a,Vec3 b,float radius,unsigned mask,int kind,const trace::Result& result,double us){
  if(count<samples.size())samples[count++]={o,a,b,radius,mask,kind,result,us};
 }
 template<class FilterFor> void compare(FilterFor filterFor){
  if(disabledBatch)return;
  if(count<4){source_camera::log("Native batch shadow: skipped, direct samples="+std::to_string(count));return;}
  auto object=samples[0].object;
  if(!batchBinding(object)){disabledBatch=true;source_camera::log("Native batch shadow: profile rejected; direct remains active");return;}
  auto first=samples[0];query_experiment::Region region{first.a,first.a};
  auto expand=[&](Vec3 p,float r){region.lo={std::min(region.lo.x,p.x-r),std::min(region.lo.y,p.y-r),std::min(region.lo.z,p.z-r)};
   region.hi={std::max(region.hi.x,p.x+r),std::max(region.hi.y,p.y+r),std::max(region.hi.z,p.z+r)};};
  for(unsigned i=0;i<count;++i){const auto& s=samples[i];if(s.object!=object)return;expand(s.a,s.radius+1);expand(s.b,s.radius+1);}
  if(!region.valid()){source_camera::log("Native batch shadow: skipped, query region too large");return;}
  auto v=*reinterpret_cast<void***>(object);const auto setupStart=Clock::now();
  OwnedList owned(object);if(!owned.list){disabledBatch=true;source_camera::log("Native batch shadow: allocation failed");return;}
  reinterpret_cast<Setup>(v[7])(object,region.lo,region.hi,owned.list);
  double setupUs=micros(setupStart),directUs=0,batchUs=0;unsigned compared=0,mismatch=0;
  for(unsigned i=0;i<count;++i){
   const auto& s=samples[i];if(!region.contains(s.a,s.b,s.radius))continue;
   trace::GuardedResult out;auto ray=s.radius>0?trace::hull(s.a,s.b,s.radius):trace::ray(s.a,s.b);
   auto filter=filterFor(s.kind);const auto t=Clock::now();
   reinterpret_cast<Trace>(v[8])(object,ray,owned.list,s.mask,&filter,&out.result);
   batchUs+=micros(t);directUs+=s.directUs;++compared;
   if(!out.intact()||!(s.radius>0?trace::validHull(out.result,s.a,s.b,s.radius):trace::valid(out.result,s.a,s.b))||
    !query_experiment::equivalent(s.result,out.result)){++mismatch;disabledBatch=true;break;}
  }
  const auto freeStart=Clock::now();owned.close();const auto freeUs=micros(freeStart);
  source_camera::log("Native batch shadow: compared="+std::to_string(compared)+" mismatch="+std::to_string(mismatch)+
   " direct_us="+std::to_string(unsigned(directUs))+" setup_us="+std::to_string(unsigned(setupUs))+" batch_us="+std::to_string(unsigned(batchUs))+" free_us="+std::to_string(unsigned(freeUs)));
 }
};
inline thread_local BatchCapture* capture=nullptr;
struct CaptureScope {
 BatchCapture* previous;
 explicit CaptureScope(BatchCapture* c):previous(capture){capture=c;}
 ~CaptureScope(){capture=previous;}
};
inline bool sampleDue(uint32_t epoch,uint64_t now){
 static thread_local uint32_t lastEpoch=0;static thread_local uint64_t next=0;
 if(lastEpoch!=epoch){lastEpoch=epoch;next=now+3000;}
 if(now<next)return false;next=now+10000;return true;
}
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
// Compare pointers only against same-callback, serial-bearing raw entries.
// No native entity getter or pointer dereference is introduced.
inline void spatialCompare(Vec3 center,const std::vector<std::pair<uint32_t,uint32_t>>& expected){
 if(disabledSpatial||expected.empty()||!wall::finite(center))return;
 auto o=partition();if(!o){disabledSpatial=true;source_camera::log("Native spatial shadow: profile rejected");return;}
 void* methods[]={reinterpret_cast<void*>(&collect)};
 SpatialCollector collector;collector.methods=methods;
 const Vec3 extent{1440,1440,1440},lo=center-extent,hi=center+extent;
 using Enumerate=void(__thiscall*)(void*,int,const Vec3&,const Vec3&,bool,void*);
 auto v=*reinterpret_cast<void***>(o);
 const auto t=Clock::now();reinterpret_cast<Enumerate>(v[13])(o,0x80,lo,hi,false,&collector);auto us=micros(t);
 std::sort(collector.addresses.begin(),collector.addresses.begin()+collector.count);
 std::vector<uint32_t> reference,candidate;reference.reserve(expected.size());candidate.reserve(expected.size());
 for(const auto& e:expected){reference.push_back(e.first);if(std::binary_search(collector.addresses.begin(),collector.addresses.begin()+collector.count,e.second))candidate.push_back(e.first);}
 auto coverage=query_experiment::compareCoverage(std::move(reference),std::move(candidate));
 source_camera::log("Native spatial shadow: objects="+std::to_string(collector.count)+" expected="+std::to_string(coverage.expected)+
  " matched="+std::to_string(coverage.found)+" missing="+std::to_string(coverage.missing)+" overflow="+std::to_string(collector.overflow)+" query_us="+std::to_string(unsigned(us)));
 // A miss can reflect either the partition membership or pointer identity.
 // Do not treat raw pointer equality as a verified general conversion.
 if(collector.overflow||coverage.missing)disabledSpatial=true;
}
}
#endif
