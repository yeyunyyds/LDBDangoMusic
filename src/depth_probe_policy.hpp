#pragma once
#include "wall_panel.hpp"
namespace dango::depth_probe {
enum class Mode:unsigned {Off,A2Viewport,A2Target,A2Clear,A,SourceAlpha,B2};
inline Mode next(Mode m){return static_cast<Mode>((unsigned(m)+1)%7);}
inline bool early(Mode m){return m==Mode::A2Viewport||m==Mode::A2Target||m==Mode::A2Clear;}
inline bool weaponBoundary(float oldMin,float oldMax,float newMin,float newMax){return std::abs(oldMin)<.0001f&&std::abs(oldMax-1.f)<.0001f&&std::abs(newMin)<.0001f&&newMax>.001f&&newMax<=.12f;}
struct Heading {
 uint32_t epoch=0;uint64_t tick=0;float yaw=0;bool ready=false;
 void reset(){*this={};}
 wall::Panel update(const GameCameraFrame& frame,const CameraPose& pose){
  auto horizontal=Vec3{pose.forward.x,pose.forward.y,0};
  if(length(horizontal)>.02f){
   float desired=std::atan2(horizontal.y,horizontal.x);
   if(!ready||epoch!=frame.epoch||frame.tick<tick||frame.tick-tick>1000){yaw=desired;ready=true;}
   else if(frame.tick>tick){float dt=std::min(.1f,float(frame.tick-tick)*.001f);yaw+=std::remainder(desired-yaw,6.283185307f)*(1-std::exp(-dt*7.f));}
  }
  epoch=frame.epoch;tick=frame.tick;
  auto f=Vec3{std::cos(yaw),std::sin(yaw),0};auto r=Vec3{f.y,-f.x,0};
  return {pose.eye+f*180.f+Vec3{0,0,-5},f*-1,r,{0,0,1},125,22,frame.epoch};
 }
};
inline bool compatible(unsigned tw,unsigned th,unsigned dw,unsigned dh,unsigned tm,unsigned dm,unsigned tq,unsigned dq,bool same,bool viewport){
 return same&&viewport&&tw&&th&&tw==dw&&th==dh&&tm==dm&&tq==dq;
}
inline bool surfaceCompatible(unsigned tw,unsigned th,unsigned dw,unsigned dh,unsigned tm,unsigned dm,unsigned tq,unsigned dq){
 return compatible(tw,th,dw,dh,tm,dm,tq,dq,true,true);
}
}
