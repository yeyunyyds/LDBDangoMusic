#include "world_follow_motion.hpp"
#include "lyrics_settings.hpp"
#include <cassert>
using namespace dango;
int main(){
 using namespace world_follow;
 auto defaults=decodeConfig(nlohmann::json::object());assert(!defaults.worldFollow&&defaults.worldFollowOcclusion&&defaults.worldFollowFallback&&defaults.worldFollowLayout==1&&defaults.worldFollowMs==350);
 defaults.worldFollow=true;defaults.worldFollowLayout=2;defaults.worldFollowDistance=350;defaults.worldFollowMs=650;defaults.worldFollowTilt=25;defaults.worldFollowOcclusion=false;defaults.worldFollowFallback=false;
 defaults.worldFollowHeight=-22;defaults.worldFollowX=16;defaults.worldFollowSpacing=.45f;defaults.worldFollowSize=1.25f;
 auto restored=decodeConfig(encodeConfig(defaults));assert(restored.worldFollowHeight==-22&&restored.worldFollowX==16&&restored.worldFollowSpacing==.45f&&restored.worldFollowSize==1.25f);assert(restored.worldFollow&&restored.worldFollowLayout==2&&restored.worldFollowDistance==350&&restored.worldFollowMs==650&&restored.worldFollowTilt==25&&!restored.worldFollowOcclusion&&!restored.worldFollowFallback);
 assert(boundary(0,1,0,.1f)&&!boundary(0,.1f,0,1)&&!boundary(0,1,0,1));
 assert(!fallback(true,true)&&fallback(false,true)&&!fallback(false,false));
 Heading h;GameCameraFrame f;f.epoch=1;CameraPose p{};p.forward={1,0,0};
 assert(h.update(f,p,100,350));auto a=h.panel(1,0,250,12),b=h.panel(1,1,250,12);
 assert(a.center.y>0&&b.center.y<0&&a.normal.x<-.9f);
 auto low=h.panel(0,0,250,0,-12,20);assert(std::abs(low.center.z+12)<.001f&&std::abs(low.center.y+20)<.001f);
 p.forward={.5f,0,.866f};assert(h.update(f,p,150,350));assert(length(h.panel(1,0,250,12).center-a.center)<.001f);
 p.forward={0,1,0};assert(h.update(f,p,200,350));assert(h.yaw>0&&h.yaw<1.57f);
 auto left=h.panel(2,0,250,12);assert(wall::dot(left.right,{std::cos(h.yaw),std::sin(h.yaw),0})>0);
 f.epoch=2;assert(h.update(f,p,201,350));assert(std::abs(h.yaw-1.570796f)<.001f);
 p.forward={0,0,1};assert(h.update(f,p,250,350));assert(std::abs(h.yaw-1.570796f)<.001f);
 // Regression: a valid Source callback with no projected glyphs must not
 // suppress the configured late-screen fallback at ordinary yaw angles.
 struct ScreenV{float x,y;};
 ScreenV center[]={{400,200},{700,200},{400,300},{700,300}};
 ScreenV outside[]={{-800,200},{-400,200},{-800,300},{-400,300}};
 assert(onScreenFootprint(center,4,1920,1080));
 assert(!onScreenFootprint(outside,4,1920,1080));
 assert(recoverEmptyProjection(true,false,true,0));
 assert(!recoverEmptyProjection(true,true,true,0));
 assert(!recoverEmptyProjection(false,false,true,0));
 assert(!recoverEmptyProjection(true,false,false,0));
 assert(!recoverEmptyProjection(true,false,true,.85f));
 assert(!fallback(true,true)&&fallback(false,true));
 // Four horizontal headings: known Source view/projection must keep the
 // world-follow panel in front of the camera, even at cardinal yaw angles.
 for(float yaw:{0.f,1.57079632679f,3.14159265359f,-1.57079632679f}){
  const Vec3 forward{std::cos(yaw),std::sin(yaw),0};
  const Vec3 right{forward.y,-forward.x,0};
  GameCameraFrame camera{};
  camera.active=1;camera.epoch=11;camera.tick=100;camera.width=1920;camera.height=1080;
  camera.worldToView={right.x,right.y,0,0,0,0,1,0,forward.x,forward.y,0,0,0,0,0,1};
  camera.worldToClip={.74f*right.x,.74f*right.y,0,0,0,0,1.18f,0,
                      1.00001f*forward.x,1.00001f*forward.y,0,-7,
                      forward.x,forward.y,0,0};
  CameraPose actual{};assert(usableCamera(camera,100,actual));
  Heading heading{};assert(heading.update(camera,actual,100,350));
  auto panel=heading.panel(0,0,250,0,12);
  std::array<wall::Vertex,4> corners{};
  assert(wall::projectPanel(panel,camera,actual,1920,1080,corners));
  assert(onScreenFootprint(corners.data(),corners.size(),1920,1080));
 }
}
