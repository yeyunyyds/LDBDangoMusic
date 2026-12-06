#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_query_runtime.hpp"
#include <stdexcept>
#include <iostream>
using namespace dango;
using namespace source_native_queries;
void check(bool ok){if(!ok)throw std::runtime_error("native-query x86 ABI fixture");}
struct Fake {void** table;unsigned alloc=0,setup=0,traces=0,free=0;int token=0;bool integrated=false,mismatch=false;};
void* __fastcall allocate(void* self,void*){auto& f=*static_cast<Fake*>(self);++f.alloc;return &f.token;}
void __fastcall release(void* self,void*,void* list){auto& f=*static_cast<Fake*>(self);check(list==&f.token);++f.free;}
void __fastcall setup(void* self,void*,const Vec3& lo,const Vec3& hi,void* list){auto& f=*static_cast<Fake*>(self);check(list==&f.token);if(f.integrated){check(lo.x<=-133&&hi.x>=136);}else check(lo.x==-8&&hi.x==8);++f.setup;}
void __fastcall batch(void* self,void*,const trace::Ray& ray,void* list,unsigned mask,void* filter,trace::Result* out){
 auto& f=*static_cast<Fake*>(self);check(list==&f.token&&(mask==trace::physicalMask||mask==trace::opticalMask)&&filter==&f&&ray.extents.x==5&&reinterpret_cast<uintptr_t>(&ray)%16==0);
 ++f.traces;*out={};out->start={ray.start.x,ray.start.y,ray.start.z};out->end=out->start+Vec3{ray.delta.x,ray.delta.y,ray.delta.z};if(f.mismatch)out->end.x+=1.f;
}
int main(){
 static_assert(sizeof(void*)==4,"x86 fixture");
 void* table[21]{};table[7]=reinterpret_cast<void*>(&setup);table[8]=reinterpret_cast<void*>(&batch);table[19]=reinterpret_cast<void*>(&allocate);table[20]=reinterpret_cast<void*>(&release);
 Fake f{table};{
  OwnedList owned(&f);check(owned.list==&f.token);
  reinterpret_cast<Setup>(table[7])(&f,Vec3{-8,-8,-8},Vec3{8,8,8},owned.list);
  auto ray=trace::hull({},{3,0,0},5);trace::GuardedResult result;
  reinterpret_cast<Trace>(table[8])(&f,ray,owned.list,0x400b,&f,&result.result);
  check(result.intact()&&trace::validHull(result.result,{},{3,0,0},5));
  owned.close();owned.close();
 }
 check(f.alloc==1&&f.setup==1&&f.traces==1&&f.free==1);
 // Exercise the actual integrated dispatch, not only standalone ABI calls.
 // A fixture table substitutes for the already-tested binary profile gate.
 Fake integrated{table};integrated.integrated=true;verifiedBatchObject=&integrated;
 disabledBatch=false;
 unsigned directChecks=0;
 auto direct=[&](trace::Result& out){++directChecks;out={};out.end={3,0,0};return true;};
 auto ray=trace::hull({},{3,0,0},5);trace::Result out;
 {
  BatchScope scope;check(activeBatch==&scope.batch);
  for(unsigned i=0;i<8;++i)check(!scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::physicalMask,&integrated,out,direct));
  check(integrated.alloc==0&&integrated.traces==0);
  check(scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::physicalMask,&integrated,out,direct)&&directChecks==1);
  check(scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::physicalMask,&integrated,out,direct)&&directChecks==1);
  check(scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::opticalMask,&integrated,out,direct)&&directChecks==2);
  auto outside=trace::hull({},{500,0,0},5);
  check(!scope.batch.query(&integrated,{},{500,0,0},5,outside,trace::physicalMask,&integrated,out,direct));
 }
 check(!activeBatch&&integrated.alloc==1&&integrated.setup==1&&integrated.traces==3&&integrated.free==1);
 {
  BatchScope scope;integrated.mismatch=true;
  for(unsigned i=0;i<8;++i)check(!scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::physicalMask,&integrated,out,direct));
  check(scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::physicalMask,&integrated,out,direct));
  check(disabledBatch&&out.end.x==3);
  check(!scope.batch.query(&integrated,{},{3,0,0},5,ray,trace::physicalMask,&integrated,out,direct));
 }
 check(integrated.free==2);
 verifiedBatchObject=nullptr;
 SpatialCollector collector;void* enumMethods[]={reinterpret_cast<void*>(&collect)};collector.methods=enumMethods;
 using Enum=int(__thiscall*)(void*,void*);auto fn=reinterpret_cast<Enum>(enumMethods[0]);
 check(fn(&collector,reinterpret_cast<void*>(0x1000))==0&&collector.addresses[0]==0x1000);
 collector.count=unsigned(collector.addresses.size());check(fn(&collector,nullptr)==1&&collector.overflow);
 std::cout<<"Passed: x86 native batch allocator/setup/trace/free ABI and partition enumerator callback\n";
}
