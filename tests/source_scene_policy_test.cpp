#include "source_scene_policy.hpp"
#include <cassert>
using namespace dango;
// No game process required: F7 matrix provenance / same-view guard.
int main(){
 using source_scene_policy::primaryViewport;
 assert(primaryViewport(0,0,1920,1080,1920,1080));
 assert(!primaryViewport(10,0,1910,1080,1920,1080));
 assert(!primaryViewport(0,10,1920,1070,1920,1080));
 assert(!primaryViewport(0,0,1024,768,1920,1080));
 assert(!primaryViewport(0,0,0,0,1920,1080));
 assert(!primaryViewport(0,0,32769,1080,32769,1080));
 // A secondary view may follow a primary capture. It must leave the
 // primary snapshot intact, not invalidate it before viewport filtering.
 GameCameraFrame src{},stage{};
 src.active=stage.active=1;src.epoch=stage.epoch=7;
 src.width=stage.width=1920;src.height=stage.height=1080;
 src.tick=100;stage.tick=104;
 src.worldToView={0,-1,0,0,0,0,1,0,1,0,0,0,0,0,0,1};
 stage.worldToView=src.worldToView;
 src.worldToClip={0,-1.08f,0,0,0,0,1.72f,0,1.00001f,0,0,-1,1,0,0,0};
 stage.worldToClip={0,-.74f,0,0,0,0,1.18f,0,1.00001f,0,0,-7,1,0,0,0};
 assert(source_scene_policy::matches(stage,src,110));
 assert(source_scene_policy::stageMatchesRender(stage,7,1920,1080,110));
 assert(!source_scene_policy::stageMatchesRender(stage,8,1920,1080,110));
 assert(!source_scene_policy::stageMatchesRender(stage,7,1280,1080,110));
 assert(!source_scene_policy::stageMatchesRender(stage,7,1920,1080,650));
 auto invalidStage=stage;invalidStage.worldToClip.fill(0);
 assert(!source_scene_policy::stageMatchesRender(invalidStage,7,1920,1080,110));
 // A valid F7 stage must replace BOTH matrices as a coherent pair, even if
 // the previously read VEngineClient view had become unusable.
 auto adopted=src;adopted.worldToView.fill(0);adopted.worldToClip.fill(0);
 CameraPose adoptedPose{};
 assert(source_scene_policy::adoptStage(adopted,adoptedPose,stage));
 assert(adopted.worldToView==stage.worldToView);
 assert(adopted.worldToClip==stage.worldToClip);
 CameraPose checkedPose{};
 assert(cameraPose(adopted,checkedPose));
 assert(length(adoptedPose.eye-checkedPose.eye)<.0001f);
 auto broken=stage;broken.worldToClip.fill(0);
 assert(!source_scene_policy::adoptStage(adopted,adoptedPose,broken));
 assert(adopted.worldToClip==stage.worldToClip);
 using source_scene_policy::SurfaceIdentity;
 using source_scene_policy::SurfaceMatch;
 using source_scene_policy::classifySurfaces;
 assert(classifySurfaces({}, {})==SurfaceMatch::Missing);
 assert(!source_scene_policy::sameSurfaces({},{}));
 SurfaceIdentity a{1,2,3}, b{1,2,3};
 assert(source_scene_policy::sameSurfaces(a,b));
 b.device=7;assert(!source_scene_policy::sameSurfaces(a,b));
 assert(classifySurfaces(a,b)==SurfaceMatch::Device);
 b=a;b.rt=9;assert(!source_scene_policy::sameSurfaces(a,b));
 assert(classifySurfaces(a,b)==SurfaceMatch::RenderTarget);
 b=a;b.ds=9;assert(!source_scene_policy::sameSurfaces(a,b));
 assert(classifySurfaces(a,b)==SurfaceMatch::DepthStencil);
 b=a;b.rt=0;assert(!source_scene_policy::sameSurfaces(a,b));
 assert(classifySurfaces(a,b)==SurfaceMatch::Missing);
 assert(classifySurfaces(a,a)==SurfaceMatch::Match);
 auto bad=stage;bad.epoch++;assert(!source_scene_policy::matches(bad,src,110));
 bad=stage;bad.width=1280;assert(!source_scene_policy::matches(bad,src,110));
 bad=stage;bad.tick=1;assert(!source_scene_policy::matches(bad,src,600));
 bad=stage;bad.worldToView[3]=120;bad.worldToClip[3]=120;
 assert(!source_scene_policy::matches(bad,src,110));
 bad=stage;bad.worldToClip[15]=100;
 assert(!source_scene_policy::matches(bad,src,110));
 assert(source_scene_policy::matches(stage,src,300)); // very slow same render
 assert(source_scene_policy::matches(stage,src,600)); // 500ms current-frame limit
 assert(!source_scene_policy::matches(stage,src,650)); // beyond 500ms cap
}
