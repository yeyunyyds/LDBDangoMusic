#include "native_world_geometry.hpp"
#include <cassert>
using namespace dango;
int main(){
 world_follow::Heading h;h.ready=true;h.epoch=8;h.yaw=0;h.eye={1,2,3};
 native_world::Layout batch;batch.epoch=8;batch.tick=100;batch.distance=250;batch.style=0;batch.height=-12;
 native_world::Glyph glyph{0,0,20,10,0,0xff00aabb,0};native_world::GlyphGeometry out;
 assert(native_world::glyphGeometry(h,batch,glyph,out));assert(out.color==glyph.color);
 assert(std::abs(out.points[0].x-251)<1e-3f);
 assert(std::abs(out.points[0].z-out.points[2].z-10)<1e-3f);
 assert(std::abs(out.points[0].y-out.points[1].y-20)<1e-3f);
 assert(native_world::validLayout(batch,8,100)&&native_world::validLayout(batch,8,450));
 assert(!native_world::validLayout(batch,8,451)&&!native_world::validLayout(batch,9,100));
 glyph.slot=-1;glyph.x=25;glyph.angle=.4f;assert(native_world::glyphGeometry(h,batch,glyph,out));
 glyph.width=0;assert(!native_world::glyphGeometry(h,batch,glyph,out));
}
