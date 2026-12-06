#pragma once
#include "source_query_experiments.hpp"
namespace dango::native_query {
struct BatchRegion {
 static constexpr unsigned warmup=8;
 query_experiment::Region region{};
 unsigned seen=0;
 bool rejected=false;
 void observe(Vec3 a,Vec3 b,float radius){
  if(rejected||seen>=warmup)return;
  if(!wall::finite(a)||!wall::finite(b)||!std::isfinite(radius)||radius<0||radius>32){rejected=true;return;}
  if(!seen)region={a,a};
  auto expand=[&](Vec3 p){
   const float r=radius+128.f;
   region.lo={std::min(region.lo.x,p.x-r),std::min(region.lo.y,p.y-r),std::min(region.lo.z,p.z-r)};
   region.hi={std::max(region.hi.x,p.x+r),std::max(region.hi.y,p.y+r),std::max(region.hi.z,p.z+r)};
  };
  expand(a);expand(b);++seen;if(!region.valid())rejected=true;
 }
 bool ready()const{return !rejected&&seen==warmup&&region.valid();}
 bool contains(Vec3 a,Vec3 b,float radius)const{return ready()&&region.contains(a,b,radius);}
};
// Full audit before first use on each map, then at most 5s between audits.
struct SpatialGate {
 uint32_t epoch=0;uint64_t lastAudit=0;bool trusted=false,disabled=false;
 void begin(uint32_t e){if(e!=epoch){epoch=e;lastAudit=0;trusted=false;}}
 bool audit(uint64_t now)const{return !trusted||now<lastAudit||now-lastAudit>=5000;}
 void checked(uint64_t now,unsigned expected,unsigned missing){
  lastAudit=now;
  if(missing){disabled=true;trusted=false;}
  else if(expected)trusted=true;
 }
};
}
