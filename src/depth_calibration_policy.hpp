#pragma once
#include "world_camera.hpp"
#include <cstring>
#include <limits>
namespace dango::depth_calibration {
inline int next(int mode){return (mode+1)%4;}
inline float distance(int mode){return mode==1?100.f:mode==2?250.f:500.f;}
// D3D shader comment CTAB offsets are relative to the header after FOURCC.
// Accept only a named float4, 4-register constant; never guess c8.
inline int registerOf(const uint32_t* code,size_t words){
 if(!code||words<3)return -1;
 for(size_t i=1;i+2<words;++i){
  if((code[i]&0xffffu)!=0xfffeu)continue;
  size_t n=(code[i]>>16)&0x7fffu;
  if(!n||n>words-i-1||code[i+1]!=0x42415443u||n<8)continue;
  const auto* b=reinterpret_cast<const unsigned char*>(code+i+2);const size_t bytes=(n-1)*4;
  auto u32=[&](size_t off){uint32_t v=0;if(off<=bytes&&bytes-off>=4)std::memcpy(&v,b+off,4);return v;};
  auto u16=[&](size_t off){uint16_t v=0;if(off<=bytes&&bytes-off>=2)std::memcpy(&v,b+off,2);return v;};
  if(u32(0)!=28)continue;
  const size_t count=u32(12),start=u32(16);
  if(start>bytes||count>(bytes-start)/20)continue;
  for(size_t j=0;j<count;++j){
   const size_t at=start+20*j,name=u32(at);constexpr char target[]="cViewProj";
   if(name>bytes||bytes-name<sizeof(target)||std::memcmp(b+name,target,sizeof(target)))continue;
   unsigned reg=u16(at+6);if(u16(at+4)==2&&u16(at+8)==4&&reg<=252)return int(reg);
  }
 }
 return -1;
}
inline Matrix4 transpose(const Matrix4& m){Matrix4 out{};for(int r=0;r<4;++r)for(int c=0;c<4;++c)out[r*4+c]=m[c*4+r];return out;}
inline bool same(const Matrix4& a,const Matrix4& b){for(size_t i=0;i<a.size();++i)if(!std::isfinite(a[i])||!std::isfinite(b[i])||std::abs(a[i]-b[i])>1e-5f*std::max({1.f,std::abs(a[i]),std::abs(b[i])}))return false;return true;}
// The verified scene matrix uses register rows. Confirm camera origin/direction
// by the perspective W row; do not accept a weapon-only or unrelated view.
inline bool sceneCompatible(const Matrix4& scene,const Matrix4& source,const CameraPose& pose){
 for(float v:scene)if(!std::isfinite(v))return false;
 auto n=Vec3{scene[12],scene[13],scene[14]};auto s=Vec3{source[12],source[13],source[14]};
 if(length(n)<.9f||length(n)>1.1f||length(n-s)>.005f||std::abs(scene[15]-source[15])>2.f)return false;
 for(float dist:{100.f,250.f,500.f}){Vec3 ndc{};if(!transform(scene,pose.eye+pose.forward*dist,ndc,true)||ndc.z<=0||ndc.z>=1||std::abs(ndc.x)>.04f||std::abs(ndc.y)>.04f)return false;}
 return true;
}
struct Delta {float xy=0,z=0;unsigned valid=0;};
inline Delta compare(const Matrix4& a,const Matrix4& b,const CameraPose& p){
 Delta d;for(float dist:{100.f,250.f,500.f})for(float side:{-.25f,0.f,.25f}){
  auto pos=p.eye+p.forward*dist+p.right*(dist*side)+p.up*(dist*.1f);Vec3 x,y;
  if(!transform(a,pos,x,true)||!transform(b,pos,y,true))continue;
  d.xy=std::max({d.xy,std::abs(x.x-y.x),std::abs(x.y-y.y)});d.z=std::max(d.z,std::abs(x.z-y.z));++d.valid;
 }
 return d;
}
}
