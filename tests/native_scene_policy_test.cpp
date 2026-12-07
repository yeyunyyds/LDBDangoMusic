#include "native_scene_policy.hpp"
#include <cassert>
using namespace dango;
static Matrix4 matrix(float nearPlane,float x=.737271f,float y=1.179634f){return {0,-x,0,0,0,0,y,0,1.000007f,0,0,-nearPlane,1,0,0,0};}
int main(){
 GameCameraFrame f;f.active=1;f.worldToView={0,-1,0,0,0,0,1,0,1,0,0,0,0,0,0,1};f.worldToClip=matrix(7);
 CameraPose pose;assert(cameraPose(f,pose));
 native_scene::Candidates c;depth_calibration::Delta d{};
 c.add(matrix(2));c.add(matrix(2));assert(!c.corroborate(f.worldToClip,pose,d));
 c.add(matrix(7));assert(!c.corroborate(f.worldToClip,pose,d));
 c.add(matrix(7));assert(c.corroborate(f.worldToClip,pose,d)&&d.valid==9);
 assert(c.corroborate(matrix(2),pose,d));assert(!c.corroborate(matrix(1),pose,d));
 assert(!c.corroborate(matrix(7,1.076964f,1.723142f),pose,d));
 for(int i=10;i<20;++i)c.add(matrix(float(i)));assert(c.overflow&&!c.corroborate(f.worldToClip,pose,d));
}
