#include "native_world_mesh_policy.hpp"
#include <cassert>
#include <cstring>
#include <cmath>
using namespace dango;
int main(){
 auto m=std::make_shared<native_world::Mask>();m->width=2;m->height=2;m->alpha={0,64,128,255};
 native_world::AtlasLayoutCache cache;
 auto a=cache.locate(m);assert(a&&a->page==0);
 auto uv=a->uv;assert(cache.dirty[0]);
 auto b=cache.locate(m);assert(b&&b->page==0&&!std::memcmp(&b->uv,&uv,sizeof(uv)));
 native_world::GlyphGeometry geom{};geom.color=0xaabbccdd;
 geom.points={Vec3{1,2,3},Vec3{4,5,6},Vec3{7,8,9},Vec3{10,11,12}};
 native_world::TextQuad q{};assert(native_world::makeTextQuad(geom,uv,0,q));
 assert(q.vertices[0].position.x==1&&q.vertices[3].position.z==12&&q.vertices[0].argb==geom.color);
 assert(std::abs(q.vertices[0].u-uv.u0)<.0001f&&std::abs(q.vertices[3].v-uv.v1)<.0001f);
 uint16_t indices[12]{};native_world::writeQuadIndices(indices,0);native_world::writeQuadIndices(indices,1);
 const uint16_t target[]={0,2,1,1,2,3,4,6,5,5,6,7};
 for(int i=0;i<12;++i)assert(indices[i]==target[i]);
 native_world::writeQuadIndices(indices,0,513);native_world::writeQuadIndices(indices,1,513);
 for(int i=0;i<12;++i)assert(indices[i]==target[i]+513);
 q.vertices[0].u=9;auto bad=uv;bad.u1=bad.u0;assert(!native_world::makeTextQuad(geom,bad,0,q));
 for(unsigned i=0;i<3;++i){auto n=std::make_shared<native_world::Mask>();n->width=900;n->height=900;n->alpha.resize(810000,128);assert(cache.locate(n));}
 assert(cache.pages.size()<=4);
 cache.reset();assert(cache.pages.empty()&&cache.locations.empty());
}
