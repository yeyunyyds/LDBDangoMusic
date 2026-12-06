#pragma once
#include "source_trace_contract.hpp"
#include <algorithm>
#include <vector>
namespace dango::query_experiment {
// Value-only experiment policy. Native entry points are deliberately absent.
// A provider must be independently verified before being wired to game code.
struct Region {
 Vec3 lo,hi;
 bool valid()const{
  auto d=hi-lo;
  return wall::finite(lo)&&wall::finite(hi)&&d.x>0&&d.y>0&&d.z>0&&d.x<=2048&&d.y<=2048&&d.z<=2048;
 }
 bool contains(Vec3 a,Vec3 b,float radius)const{
  if(!valid()||!wall::finite(a)||!wall::finite(b)||!std::isfinite(radius)||radius<0||radius>32)return false;
  return std::min(a.x,b.x)-radius>=lo.x&&std::max(a.x,b.x)+radius<=hi.x&&
         std::min(a.y,b.y)-radius>=lo.y&&std::max(a.y,b.y)+radius<=hi.y&&
         std::min(a.z,b.z)-radius>=lo.z&&std::max(a.z,b.z)+radius<=hi.z;
 }
};
inline bool equivalent(const trace::Result& a,const trace::Result& b){
 if(a.startSolid!=b.startSolid||a.allSolid!=b.allSolid||std::abs(a.fraction-b.fraction)>0.0001f||length(a.end-b.end)>.25f)return false;
 if(a.startSolid||a.allSolid||a.fraction>=1)return true;
 return a.contents==b.contents&&a.surface.flags==b.surface.flags&&a.entity==b.entity&&
  length(a.plane.normal-b.plane.normal)<.01f&&std::abs(a.plane.distance-b.plane.distance)<.25f;
}
struct BatchReport{unsigned direct=0,compared=0,outside=0,mismatch=0;};
// Shadow comparison: direct remains authoritative, setup is released before the
// planning callback ends, mismatches disable further batch use in this session.
template<class Provider> class ShadowBatch {
 Provider& provider;Region region;bool opened=false,disabled=false;
public:
 BatchReport report;
 ShadowBatch(Provider& p,Region r):provider(p),region(r){if(region.valid())opened=provider.open(region);}
 ~ShadowBatch(){if(opened)provider.close();}
 ShadowBatch(const ShadowBatch&)=delete;ShadowBatch& operator=(const ShadowBatch&)=delete;
 bool query(Vec3 a,Vec3 b,float radius,unsigned mask,trace::Result& out){
  ++report.direct;
  const bool ok=provider.direct(a,b,radius,mask,out);
  if(!ok||!opened||disabled)return ok;
  if(!region.contains(a,b,radius)){++report.outside;return ok;}
  trace::Result candidate;++report.compared;
  const bool valid=provider.cached(a,b,radius,mask,candidate)&&(radius>0?trace::validHull(candidate,a,b,radius):trace::valid(candidate,a,b));
  if(!valid||!equivalent(out,candidate)){++report.mismatch;disabled=true;}
  return ok;
 }
};
// Compare full serial-bearing handles, not entity indices or raw object pointers.
// Candidate extras are fine (coarse partitions); missing reference actors are not.
struct Coverage{unsigned expected=0,found=0,missing=0;};
inline Coverage compareCoverage(std::vector<uint32_t> reference,std::vector<uint32_t> candidate){
 auto normalize=[](auto& ids){ids.erase(std::remove(ids.begin(),ids.end(),0xffffffffu),ids.end());std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());};
 normalize(reference);normalize(candidate);
 Coverage r;r.expected=unsigned(reference.size());
 for(auto id:reference)if(std::binary_search(candidate.begin(),candidate.end(),id))++r.found;else ++r.missing;
 return r;
}
}
