#pragma once
#include "world_follow_motion.hpp"
#include "native_world_bitmap.hpp"
#include <vector>
#include <array>
namespace dango::native_world {
// N4-A: image-independent world geometry shared with a future Source text atlas.
struct Glyph {float x=0,y=0,width=0,height=0,angle=0;uint32_t color=0;int slot=0;std::shared_ptr<const Mask> mask{};};
struct Layout {
 uint32_t epoch=0;uint64_t tick=0;int style=0,followMs=350;
 float distance=250,tilt=0,height=-12,lateral=0,spacing=.37f,size=1;
 std::vector<Glyph> glyphs;
};
struct GlyphGeometry {std::array<Vec3,4> points{};uint32_t color=0;};
inline bool glyphGeometry(const world_follow::Heading& heading,const Layout& layout,const Glyph& glyph,GlyphGeometry& out){
 if(!heading.ready||heading.epoch!=layout.epoch||
    !std::isfinite(layout.distance)||layout.distance<=0||!std::isfinite(layout.size)||layout.size<=0||
    !std::isfinite(glyph.x)||!std::isfinite(glyph.y)||!std::isfinite(glyph.width)||!std::isfinite(glyph.height)||
    !std::isfinite(glyph.angle)||glyph.width<=.001f||glyph.height<=.001f)return false;
 wall::Panel panel=glyph.slot<0
  ?heading.panel(0,0,layout.distance,0,layout.height,layout.lateral)
  :heading.panel(layout.style,std::clamp(glyph.slot,0,1),layout.distance,layout.tilt,layout.height,layout.lateral,layout.spacing);
 const auto scale=layout.size;panel.center=panel.center+panel.right*(glyph.x*scale)+panel.up*(glyph.y*scale);
 const Vec3 r=panel.right,u=panel.up;const float cs=std::cos(glyph.angle),sn=std::sin(glyph.angle);
 panel.right=r*cs+u*sn;panel.up=u*cs-r*sn;
 panel.width=glyph.width*scale;panel.height=glyph.height*scale;
 std::array<wall::WorldVertex,4> world{};if(!wall::worldQuad(panel,world))return false;
 for(size_t i=0;i<4;++i)out.points[i]=world[i].position;
 out.color=glyph.color;return true;
}
inline bool validLayout(const Layout& layout,uint32_t epoch,uint64_t tick){
 return layout.epoch==epoch&&tick>=layout.tick&&tick-layout.tick<=350&&layout.glyphs.size()<=64;
}
}
