#pragma once
#include "depth_calibration_policy.hpp"
namespace dango::source_scene_policy {
// COM IUnknown identity values are only compared within the same validated
// Source render invocation. No references survive beyond the probing call.
struct SurfaceIdentity {
 uintptr_t device=0,rt=0,ds=0;
 bool valid()const{return device&&rt&&ds;}
};
inline bool sameSurfaces(const SurfaceIdentity& stage,const SurfaceIdentity& drawing){
 return stage.valid()&&drawing.valid()&&stage.device==drawing.device&&
        stage.rt==drawing.rt&&stage.ds==drawing.ds;
}
// The stage frame is not a reusable camera cache: the current Source view,
// epoch, viewport and render invocation must agree before it can drive A2V.
inline bool matches(const GameCameraFrame& stage,const GameCameraFrame& current,
                    uint64_t at,uint64_t ageMs=120){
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
