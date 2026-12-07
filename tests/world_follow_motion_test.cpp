#include "world_follow_motion.hpp"
#include <cassert>
using namespace dango;
int main(){
 using namespace world_follow;
 assert(boundary(0,1,0,.1f)&&!boundary(0,.1f,0,1)&&!boundary(0,1,0,1));
 assert(!fallback(true,true)&&fallback(false,true)&&!fallback(false,false));
 Heading h;GameCameraFrame f;f.epoch=1;CameraPose p{};p.forward={1,0,0};
 assert(h.update(f,p,100,350));auto a=h.panel(1,0,250,12),b=h.panel(1,1,250,12);
 assert(a.center.y>0&&b.center.y<0&&a.normal.x<-.9f);
 p.forward={.5f,0,.866f};assert(h.update(f,p,150,350));assert(length(h.panel(1,0,250,12).center-a.center)<.001f);
 p.forward={0,1,0};assert(h.update(f,p,200,350));assert(h.yaw>0&&h.yaw<1.57f);
 auto left=h.panel(2,0,250,12);assert(wall::dot(left.right,{std::cos(h.yaw),std::sin(h.yaw),0})>0);
 f.epoch=2;assert(h.update(f,p,201,350));assert(std::abs(h.yaw-1.570796f)<.001f);
 p.forward={0,0,1};assert(h.update(f,p,250,350));assert(std::abs(h.yaw-1.570796f)<.001f);
}
