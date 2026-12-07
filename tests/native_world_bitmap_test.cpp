#include "native_world_bitmap.hpp"
#include "native_world_geometry.hpp"
#include <cassert>
#include <cmath>
using namespace dango;
int main(){
 std::vector<uint32_t> image={0x00ffffffu,0x40ffffffu,0x80ffffffu,0xffffffffu};
 auto m=native_world::maskFromARGB(image,2,2);
 assert(m&&m->valid()&&m->alpha.size()==4&&m->alpha[0]==0&&m->alpha[1]==64&&m->alpha[2]==128&&m->alpha[3]==255);
 assert(!native_world::maskFromARGB(image,3,3)&&!native_world::maskFromARGB(image,4097,1));
 native_world::AtlasPage atlas(8);glyphatlas::UV uv{};
 assert(atlas.append(*m,uv));
 assert(std::abs(uv.u0-1.f/8)<.00001f&&std::abs(uv.v0-1.f/8)<.00001f);
 assert(atlas.argb[0]==0u&&atlas.argb[1+8]==0x00ffffffu&&atlas.argb[2+8]==0x40ffffffu);
 assert(atlas.argb[1+16]==0x80ffffffu&&atlas.argb[2+16]==0xffffffffu&&atlas.argb[3+8]==0);
 native_world::Mask bad;bad.width=2;bad.height=2;bad.alpha={1,2,3};assert(!bad.valid()&&!atlas.append(bad,uv));
 native_world::Glyph glyph{1,2,3,4,0,0xffffffffu,0,m};assert(glyph.mask==m);
}
