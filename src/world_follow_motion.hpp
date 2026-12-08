#pragma once
#include "wall_panel.hpp"
namespace dango::world_follow {
inline bool boundary(float a,float b,float c,float d){return std::abs(a)<.0001f&&std::abs(b-1)<.0001f&&std::abs(c)<.0001f&&d>.001f&&d<=.12f;}
struct Heading {
 bool ready=false;uint32_t epoch=0;uint64_t tick=0;float yaw=0;Vec3 eye{};
 void reset(){*this={};}
 bool update(const GameCameraFrame& frame,const CameraPose& pose,uint64_t now,int followMs){
  auto f=Vec3{pose.forward.x,pose.forward.y,0};bool horizontal=length(f)>.02f;
  if(!ready||epoch!=frame.epoch||now<tick||now-tick>1000||length(pose.eye-eye)>384){
   if(!horizontal){reset();return false;}
   ready=true;yaw=std::atan2(f.y,f.x);eye=pose.eye;
  }else if(now>tick){
   const float dt=std::min(float(now-tick),100.f);
   const float a=1-std::exp(-3.f*dt/std::max(followMs,1));
   if(horizontal)yaw+=std::remainder(std::atan2(f.y,f.x)-yaw,6.283185307f)*a;
   eye.x=pose.eye.x;eye.y=pose.eye.y;eye.z+=(pose.eye.z-eye.z)*a;
  }
  epoch=frame.epoch;tick=now;return ready;
 }
 wall::Panel panel(int layout,int slot,float distance,float tilt,float height=12,float lateral=0,float spacing=.37f)const{
  float side=layout==0?0:(slot%2?1.f:-1.f);
  auto forward=Vec3{std::cos(yaw),std::sin(yaw),0},right=Vec3{forward.y,-forward.x,0};
  auto center=eye+forward*distance+right*(lateral+side*distance*spacing)+Vec3{0,0,height};
  // Right edge of left panel is farther; left edge of right panel is farther.
  float angle=layout==2?-side*tilt*.01745329252f:0;
  auto axis=right*std::cos(angle)+forward*std::sin(angle);
  auto normal=wall::cross(axis,{0,0,1});
  // Source right cross up points toward camera.
  return {center,normal,axis,{0,0,1},distance*(layout==0?1.10f:.58f),height,epoch};
 }
};
// The A2V callback can report a handled frame even when projection rejected
// every glyph. Treat an empty *on-screen* footprint as an unavailable frame,
// not as proof that a depth-tested subtitle was drawn. Actual depth occlusion
// still counts as handled: the GPU can hide valid geometry behind walls.
template<class V> inline bool onScreenFootprint(const V* vertices,size_t count,float width,float height){
 if(!vertices||!count||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
 float minX=INFINITY,maxX=-INFINITY,minY=INFINITY,maxY=-INFINITY;
 for(size_t i=0;i<count;++i){
  if(!std::isfinite(vertices[i].x)||!std::isfinite(vertices[i].y))return false;
  minX=std::min(minX,vertices[i].x);maxX=std::max(maxX,vertices[i].x);
  minY=std::min(minY,vertices[i].y);maxY=std::max(maxY,vertices[i].y);
 }
 return maxX>=0&&minX<=width&&maxY>=0&&minY<=height;
}
// Keep deliberately off-screen high-pitch text off screen: vertical tracking is
// explicitly disabled. Recover a horizontal-heading projection failure only.
inline bool recoverEmptyProjection(bool hasGlyphs,bool anyOnScreen,bool enabled,float forwardZ){
 return enabled&&hasGlyphs&&!anyOnScreen&&std::isfinite(forwardZ)&&std::abs(forwardZ)<.70f;
}
inline bool fallback(bool handled,bool enabled){return enabled&&!handled;}
}
