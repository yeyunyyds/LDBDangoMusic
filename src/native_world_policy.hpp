#pragma once
#include "world_camera.hpp"
namespace dango::native_world {
// Test-only geometry; no D3D state or clip-space projection is used for drawing.
struct Quad {std::array<Vec3,4> vertices{};};
inline bool makeQuad(const CameraPose& pose,float distance,Quad& out){
 if(!std::isfinite(distance)||distance<16||distance>1000)return false;
 for(auto v:{pose.eye,pose.forward,pose.right,pose.up})if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
 if(std::abs(length(pose.forward)-1)>.02f||std::abs(length(pose.right)-1)>.02f||std::abs(length(pose.up)-1)>.02f)return false;
 auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
 if(std::abs(dot(pose.forward,pose.right))>.05f||std::abs(dot(pose.forward,pose.up))>.05f||std::abs(dot(pose.right,pose.up))>.05f)return false;
 auto center=pose.eye+pose.forward*distance+pose.up*(distance*.04f);
 auto x=pose.right*(distance*.10f),y=pose.up*(distance*.045f);
 out.vertices={center-x+y,center-x-y,center+x-y,center+x+y};return true;
}
inline int nextMode(int mode){return mode>=5?0:mode+1;}
inline float probeDistance(int mode){return mode==1||mode==3?64.f:mode==2||mode==4||mode==5?250.f:0.f;}
inline bool probeDepth(int mode){return mode!=3;}
inline const char* modeLabel(int mode){switch(mode){case 1:return "64 depth";case 2:return "250 depth";case 3:return "64 NO DEPTH";case 4:return "lyric geometry depth";case 5:return "native TEXTURED lyrics";default:return "off";}}
inline bool primaryRect(int x,int y,int w,int h,int screenW,int screenH){
 return !x&&!y&&w>=64&&h>=64&&w<=32768&&h<=32768&&w==screenW&&h==screenH;
}
}
