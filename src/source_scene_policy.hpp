#pragma once
#include "depth_calibration_policy.hpp"
namespace dango::source_scene_policy {
// A secondary Source PostViewDrawScene pass must never destroy a previously
// accepted main-scene capture, even if it runs later in the same render.
inline bool primaryViewport(int x,int y,int w,int h,int sw,int sh){
 return x==0&&y==0&&w>=64&&h>=64&&w<=32768&&h<=32768&&
        w==sw&&h==sh;
}
// COM IUnknown identity values are only compared within the same validated
// Source render invocation. No references survive beyond the probing call.
struct SurfaceIdentity {
 uintptr_t device=0,rt=0,ds=0;
 bool valid()const{return device&&rt&&ds;}
};
enum class SurfaceMatch : unsigned {Match,Missing,Device,RenderTarget,DepthStencil};
inline SurfaceMatch classifySurfaces(const SurfaceIdentity& stage,const SurfaceIdentity& drawing){
 if(!stage.valid()||!drawing.valid())return SurfaceMatch::Missing;
 if(stage.device!=drawing.device)return SurfaceMatch::Device;
 if(stage.rt!=drawing.rt)return SurfaceMatch::RenderTarget;
 if(stage.ds!=drawing.ds)return SurfaceMatch::DepthStencil;
 return SurfaceMatch::Match;
}
inline bool sameSurfaces(const SurfaceIdentity& stage,const SurfaceIdentity& drawing){
 return classifySurfaces(stage,drawing)==SurfaceMatch::Match;
}
// The stage frame is not a reusable camera cache: the current Source view,
// epoch, viewport and render invocation must agree before it can drive A2V.
// The native-stage caller additionally requires an identical View_Render serial
// and thread. A 500ms cap (matching cameraFrameFresh) tolerates a very slow
// single render invocation without permitting previous-frame reuse.
// The clip and view matrices returned by native GetMatrices are an atomic
// camera observation. Never splice only one into a VEngineClient frame.
inline bool adoptStage(GameCameraFrame& current,CameraPose& pose,const GameCameraFrame& stage){
 CameraPose fromStage{};
 if(!stage.active||!cameraPose(stage,fromStage))return false;
 current=stage;pose=fromStage;return true;
}
// A verified native main-scene snapshot is authoritative in its own Source
// View_Render invocation. Do not require the VEngineClient global camera to
// remain valid after PostViewDrawScene: that older API may describe a different
// pass when the next D3D viewport transition fires.
inline bool stageMatchesRender(const GameCameraFrame& stage,uint32_t epoch,
                               unsigned width,unsigned height,uint64_t at){
 if(!stage.active||!stage.epoch||stage.epoch!=epoch||
    stage.width!=width||stage.height!=height||
    !cameraFrameFresh(stage,at))return false;
 CameraPose p{};
 return cameraPose(stage,p);
}
inline bool matches(const GameCameraFrame& stage,const GameCameraFrame& current,
                    uint64_t at,uint64_t ageMs=500){
 if(!stage.active||!current.active||!stage.epoch||stage.epoch!=current.epoch||
    !stage.width||!stage.height||stage.width!=current.width||stage.height!=current.height||
    !cameraFrameFresh(stage,at)||!cameraFrameFresh(current,at)||
    at<stage.tick||at-stage.tick>ageMs)return false;
 CameraPose cp{},sp{};
 if(!cameraPose(current,cp)||!cameraPose(stage,sp))return false;
 if(length(cp.eye-sp.eye)>2.f||
    length(cp.forward-sp.forward)>.012f)return false;
 // F7's scene W row and Source's current view must agree. Reject stale
 // matrices and unrelated render passes, never guess a camera position.
 return depth_calibration::sceneCompatible(stage.worldToClip,current.worldToClip,cp);
}
}
