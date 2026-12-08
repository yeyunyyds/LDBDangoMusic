#include "source_scene_policy.hpp"
#include <cassert>
using namespace dango;
// No game process required: F7 matrix provenance / same-view guard.
int main(){
 GameCameraFrame src{},stage{};
 src.active=stage.active=1;src.epoch=stage.epoch=7;
 src.width=stage.width=1920;src.height=stage.height=1080;
 src.tick=100;stage.tick=104;
 src.worldToView={0,-1,0,0,0,0,1,0,1,0,0,0,0,0,0,1};
 stage.worldToView=src.worldToView;
 src.worldToClip={0,-1.08f,0,0,0,0,1.72f,0,1.00001f,0,0,-1,1,0,0,0};
 stage.worldToClip={0,-.74f,0,0,0,0,1.18f,0,1.00001f,0,0,-7,1,0,0,0};
 assert(source_scene_policy::matches(stage,src,110));
 auto bad=stage;bad.epoch++;assert(!source_scene_policy::matches(bad,src,110));
 bad=stage;bad.width=1280;assert(!source_scene_policy::matches(bad,src,110));
 bad=stage;bad.tick=1;assert(!source_scene_policy::matches(bad,src,130));
 bad=stage;bad.worldToView[3]=120;bad.worldToClip[3]=120;
 assert(!source_scene_policy::matches(bad,src,110));
 bad=stage;bad.worldToClip[15]=100;
 assert(!source_scene_policy::matches(bad,src,110));
 assert(!source_scene_policy::matches(stage,src,300));
}
