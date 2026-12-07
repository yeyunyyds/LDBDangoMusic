#pragma once
#include "glyph_atlas.hpp"
#include <cstdint>
#include <memory>
#include <vector>
#include <algorithm>
namespace dango::native_world {
struct Mask {
 unsigned width=0,height=0;std::vector<uint8_t> alpha;
 bool valid()const noexcept{return width&&height&&width<=4096&&height<=4096&&size_t(width)*height==alpha.size()&&alpha.size()<=1024u*1024u;}
 size_t bytes()const noexcept{return alpha.size();}
};
// Own all bytes independently of GDI and IDirect3DTexture9; A8 saves 75%
// of the old per-glyph ARGB buffer size on the cross-thread transport.
template<class T> inline std::shared_ptr<const Mask> maskFromARGB(const std::vector<T>& pixels,unsigned width,unsigned height){
 static_assert(sizeof(T)==4,"32-bit ARGB required");
 const size_t size=size_t(width)*height;
 if(!width||!height||width>4096||height>4096||size>1024u*1024u||pixels.size()!=size)return {};
 auto result=std::make_shared<Mask>();result->width=width;result->height=height;result->alpha.resize(size);
 for(size_t i=0;i<size;++i)result->alpha[i]=uint8_t(uint32_t(pixels[i])>>24);
 return result;
}
// Software conformance image for the future Source ITextureRegenerator.
// The copied alpha is 1:1 with the original GDI glyph or blurred halo.
struct AtlasPage {
 glyphatlas::Shelf shelf;std::vector<uint32_t> argb;
 explicit AtlasPage(unsigned side=1024):shelf{side,0,0,0},argb(size_t(side)*side,0){}
 bool append(const Mask& mask,glyphatlas::UV& uv){
  if(!mask.valid()||shelf.side<3||mask.width>shelf.side-2||mask.height>shelf.side-2)return false;
  glyphatlas::Rect r;if(!shelf.reserve(mask.width,mask.height,r))return false;
  for(unsigned y=0;y<mask.height;++y)
   for(unsigned x=0;x<mask.width;++x)
    argb[(r.y+y)*shelf.side+r.x+x]=(uint32_t(mask.alpha[size_t(y)*mask.width+x])<<24)|0x00ffffffu;
  uv=glyphatlas::uv(r,shelf.side);return true;
 }
};
}
