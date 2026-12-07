#pragma once
#include "native_world_geometry.hpp"
#include <map>
#include <memory>
#include <vector>
namespace dango::native_world {
struct TextVertex {Vec3 position{};float u=0,v=0;uint32_t argb=0;};
struct TextQuad {std::array<TextVertex,4> vertices{};unsigned page=0;};
inline bool makeTextQuad(const GlyphGeometry& geom,glyphatlas::UV uv,unsigned page,TextQuad& out){
 for(const auto& p:geom.points)if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return false;
 if(!std::isfinite(uv.u0)||!std::isfinite(uv.u1)||!std::isfinite(uv.v0)||!std::isfinite(uv.v1)||uv.u0<0||uv.v0<0||uv.u1>1||uv.v1>1||uv.u0>=uv.u1||uv.v0>=uv.v1)return false;
 out.page=page;
 const float us[]={uv.u0,uv.u1,uv.u0,uv.u1},vs[]={uv.v0,uv.v0,uv.v1,uv.v1};
 for(unsigned i=0;i<4;++i)out.vertices[i]={geom.points[i],us[i],vs[i],geom.color};
 return true;
}
// One atlas placement per immutable glyph/halo mask; masks remain held by
// entries so a freed GDI/D3D glyph cannot leave a dangling pointer key.
struct AtlasLocation {unsigned page=0;glyphatlas::UV uv{};std::shared_ptr<const Mask> owner;};
struct AtlasLayoutCache {
 static constexpr unsigned side=1024,maxPages=4;
 std::vector<std::unique_ptr<AtlasPage>> pages;
 std::map<const Mask*,AtlasLocation> locations;
 std::vector<bool> dirty;
 const AtlasLocation* locate(const std::shared_ptr<const Mask>& mask){
  if(!mask||!mask->valid())return nullptr;
  auto it=locations.find(mask.get());if(it!=locations.end())return &it->second;
  unsigned page=0;glyphatlas::UV uv{};bool placed=false;
  for(;page<pages.size();++page)if(pages[page]->append(*mask,uv)){placed=true;break;}
  if(!placed&&pages.size()<maxPages){
   page=unsigned(pages.size());pages.push_back(std::make_unique<AtlasPage>(side));
   dirty.push_back(false);placed=pages.back()->append(*mask,uv);
  }
  if(!placed)return nullptr;
  dirty[page]=true;
  return &locations.emplace(mask.get(),AtlasLocation{page,uv,mask}).first->second;
 }
 void reset(){locations.clear();pages.clear();dirty.clear();}
};
inline void writeQuadIndices(uint16_t* indices,unsigned quadIndex,uint16_t firstVertex=0){
 auto offset=uint16_t(quadIndex*4+firstVertex);auto out=indices+quadIndex*6;
 const uint16_t local[]={0,2,1,1,2,3};
 for(unsigned i=0;i<6;++i)out[i]=uint16_t(offset+local[i]);
}
}
