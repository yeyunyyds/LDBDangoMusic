#include "glyph_atlas.hpp"
#include <cassert>
int main(){
 using namespace dango::glyphatlas;
 Shelf s;s.side=16;Rect a,b,c;assert(s.reserve(6,4,a)&&a.x==1&&a.y==1);
 assert(s.reserve(6,4,b)&&b.x==9&&b.y==1);
 assert(s.reserve(6,4,c)&&c.x==1&&c.y==7);
 auto t=uv(b,16);assert(t.u0==9.f/16&&t.u1==15.f/16);
 assert(!s.reserve(15,1,c));assert(!s.reserve(0,1,c));
 assert(s.reserve(6,4,c)&&c.x==9&&c.y==7);
 assert(!s.reserve(6,4,c));
}
