#pragma once
#include <algorithm>
#include <cstdint>
namespace dango::glyphatlas {
struct Rect {unsigned x=0,y=0,w=0,h=0;};
// One transparent pixel around each image, preventing adjacent glyph sampling.
struct Shelf {
 unsigned side=1024,x=0,y=0,row=0;
 bool reserve(unsigned w,unsigned h,Rect& r) noexcept {
  if(side<3||!w||!h||w>side-2||h>side-2)return false;
  unsigned nx=x,ny=y,nr=row;
  if(nx+w+2>side){nx=0;ny+=nr;nr=0;}
  if(ny+h+2>side)return false;
  r={nx+1,ny+1,w,h};x=nx+w+2;y=ny;row=std::max(nr,h+2);return true;
 }
};
struct UV {float u0=0,v0=0,u1=1,v1=1;};
inline UV uv(Rect r,unsigned side) noexcept {float s=float(side);return {r.x/s,r.y/s,(r.x+r.w)/s,(r.y+r.h)/s};}
}
