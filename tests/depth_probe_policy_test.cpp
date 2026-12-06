#include "depth_probe_policy.hpp"
#include <cassert>
using namespace dango;
int main(){
 using namespace depth_probe;
 assert(next(Mode::Off)==Mode::A2Viewport&&next(Mode::A2Viewport)==Mode::A2Target&&next(Mode::A2Target)==Mode::A2Clear&&next(Mode::A2Clear)==Mode::A&&next(Mode::A)==Mode::SourceAlpha&&next(Mode::SourceAlpha)==Mode::B2&&next(Mode::B2)==Mode::Off);
 assert(early(Mode::A2Viewport)&&early(Mode::A2Target)&&early(Mode::A2Clear)&&!early(Mode::A));
 assert(weaponBoundary(0,1,0,.1f)&&!weaponBoundary(0,.1f,0,1)&&!weaponBoundary(0,1,0,1)&&!weaponBoundary(0,1,.2f,.1f));
 assert(compatible(1920,1080,1920,1080,0,0,0,0,true,true));
 assert(!compatible(1920,1080,1024,1024,0,0,0,0,true,true));
 assert(!compatible(1920,1080,1920,1080,0,4,0,0,true,true));
 assert(!compatible(1920,1080,1920,1080,0,0,0,0,false,true));
 assert(surfaceCompatible(1920,1200,1920,1200,0,0,0,0));
 assert(!surfaceCompatible(1920,1200,1920,1200,0,4,0,0));
 Heading h;GameCameraFrame f;f.epoch=1;f.tick=100;CameraPose p{};p.forward={1,0,0};auto a=h.update(f,p);assert(std::abs(a.center.x-180)<.01f);
 p.forward={.5f,0,.866f};f.tick+=50;auto b=h.update(f,p);assert(length(b.center-a.center)<.01f);
 p.forward={0,1,0};f.tick+=50;auto c=h.update(f,p);assert(c.center.x>0&&c.center.y>0);
}
