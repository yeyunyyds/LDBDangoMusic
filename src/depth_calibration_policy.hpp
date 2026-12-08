#pragma once
#include "world_camera.hpp"
#include <cstring>
#include <limits>
namespace dango::depth_calibration {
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

// Store projection coefficients, never an old camera/view-projection matrix.
// D3D perspective rows: X/Y are scaled orthogonal axes; Z=a*W+b.
struct Projection {double x=0,y=0,a=0,b=0;};
inline double dot3(const Matrix4& m,int i,int j){
 double n=0;for(int k=0;k<3;++k)n+=double(m[i+k])*m[j+k];return n;
}
inline bool projection(const Matrix4& m,Projection& out){
 for(float v:m)if(!std::isfinite(v))return false;
 double w=dot3(m,12,12),x=std::sqrt(dot3(m,0,0)),y=std::sqrt(dot3(m,4,4));
 if(w<.998||w>1.002||x<.1||x>10||y<.1||y>10)return false;
 if(std::abs(dot3(m,0,12))/x>.001||std::abs(dot3(m,4,12))/y>.001||std::abs(dot3(m,0,4))/(x*y)>.001)return false;
 double a=dot3(m,8,12)/w,b=double(m[11])-a*m[15];
 double residual=0;for(int i=0;i<3;++i){double d=m[8+i]-a*m[12+i];residual+=d*d;}
 if(residual>1e-10||a<.999||a>1.1||b>-.05||b< -100)return false;
 out={x,y,a,b};return true;
}
inline bool sameProjection(const Projection& a,const Projection& b){
 return std::abs(a.x-b.x)<.0005&&std::abs(a.y-b.y)<.0005&&std::abs(a.a-b.a)<.000005&&std::abs(a.b-b.b)<.012;
}
inline Matrix4 rebuild(const Matrix4& current,const Projection& in,const Projection& out){
 Matrix4 m=current;
 for(int i=0;i<4;++i){m[i]=float(double(current[i])*out.x/in.x);m[4+i]=float(double(current[4+i])*out.y/in.y);m[8+i]=float(out.a*current[12+i]+(i==3?out.b:0));}
 return m;
}
struct ProjectionKey {
 uintptr_t rt=0,ds=0;uint32_t epoch=0,width=0,height=0;
 bool operator==(const ProjectionKey& o)const{return rt==o.rt&&ds==o.ds&&epoch==o.epoch&&width==o.width&&height==o.height;}
};
struct ProjectionProfile {
 ProjectionKey key{};Projection input{},scene{};unsigned confirmations=0;uint64_t tick=0,lastFrame=0;
 void reset(){*this={};}
 // A verified projection stores only lens coefficients, not an old camera view.
 // Preserve it through a temporary failure to observe a suitable scene shader,
 // while auditing periodically and enforcing the same framebuffer/epoch/FOV.
 bool ready(uint64_t now)const{return confirmations>=2&&now>=tick&&now-tick<=120000;}
 bool learn(const Matrix4& current,const Matrix4& observed,const CameraPose& pose,const ProjectionKey& k,uint64_t now,uint64_t frame){
  Projection src{},dst{};
  if(!k.rt||!k.ds||!projection(current,src)||!projection(observed,dst)||!sceneCompatible(observed,current,pose))return false;
  auto m=rebuild(current,src,dst);auto delta=compare(observed,m,pose);
  if(delta.valid!=9||delta.xy>.0005f||delta.z>.0001f){reset();return false;}
  bool related=key==k&&confirmations&&now>=tick&&now-tick<=20000&&sameProjection(scene,dst)&&(sameProjection(input,src)||sameProjection(scene,src)||sameProjection(input,scene));
  if(!related){key=k;input=src;scene=dst;confirmations=1;}
  else{
   if(!sameProjection(src,dst))input=src;
   scene=dst;
   if(lastFrame!=frame&&confirmations<2)++confirmations;
  }
  tick=now;lastFrame=frame;return true;
 }
 bool reconstruct(const Matrix4& current,const CameraPose& pose,const ProjectionKey& k,uint64_t now,Matrix4& out)const{
  Projection src{};
  if(!(key==k)||!ready(now)||!projection(current,src)||(!sameProjection(src,input)&&!sameProjection(src,scene)))return false;
  out=rebuild(current,src,scene);return sceneCompatible(out,current,pose);
 }
};

}
