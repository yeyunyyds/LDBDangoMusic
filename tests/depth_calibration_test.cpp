#include "depth_calibration_policy.hpp"
#include <cassert>
using namespace dango;
int main(){
 using namespace depth_calibration;
 uint32_t code[32]{};code[0]=0xfffe0300;code[1]=(20u<<16)|0xfffe;code[2]=0x42415443;
 auto* b=reinterpret_cast<unsigned char*>(code+3);
 auto w32=[&](size_t off,uint32_t n){std::memcpy(b+off,&n,4);};auto w16=[&](size_t off,uint16_t n){std::memcpy(b+off,&n,2);};
 w32(0,28);w32(12,1);w32(16,28);w32(28,48);w16(32,2);w16(34,8);w16(36,4);std::memcpy(b+48,"cViewProj",10);
 assert(registerOf(code,32)==8);assert(registerOf(code,5)==-1);
 w16(36,3);assert(registerOf(code,32)==-1);w16(36,4);b[48]='x';assert(registerOf(code,32)==-1);
 Matrix4 m{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};assert(same(m,transpose(transpose(m))));assert(!same(m,transpose(m)));
 CameraPose pose{};pose.forward={1,0,0};pose.right={0,-1,0};pose.up={0,0,1};
 Matrix4 scene{0,-.74f,0,0,0,0,1.18f,0,1.00001f,0,0,-7,1,0,0,0};
 Matrix4 weapon{0,-1.08f,0,0,0,0,1.72f,0,1.00001f,0,0,-1,1,0,0,0};
 assert(sceneCompatible(scene,weapon,pose));auto delta=compare(weapon,scene,pose);assert(delta.valid==9&&delta.z>.05f&&delta.xy>.05f);
 auto wrong=scene;wrong[15]=20;assert(!sceneCompatible(wrong,weapon,pose));wrong=scene;wrong[3]=100;assert(!sceneCompatible(wrong,weapon,pose));
 ProjectionProfile profile;ProjectionKey key{1,2,3,1920,1200};Matrix4 out{};
 assert(profile.learn(weapon,scene,pose,key,100,1));assert(!profile.reconstruct(weapon,pose,key,101,out));
 assert(profile.learn(weapon,scene,pose,key,101,2));assert(profile.reconstruct(weapon,pose,key,102,out));assert(compare(scene,out,pose).z<.0001f);
 assert(profile.reconstruct(scene,pose,key,103,out));auto epochChanged=key;epochChanged.epoch++;assert(!profile.reconstruct(weapon,pose,epochChanged,103,out));auto sizeChanged=key;sizeChanged.width++;assert(!profile.reconstruct(weapon,pose,sizeChanged,103,out));assert(profile.reconstruct(weapon,pose,key,20102,out));assert(!profile.reconstruct(weapon,pose,key,120102,out));
 auto other=key;other.ds=3;assert(!profile.reconstruct(weapon,pose,other,103,out));
 // One invalid scene shader sample must never destroy previous verified lens.
 Matrix4 invalidObservation=scene;invalidObservation[15]=100;
 assert(!profile.learn(weapon,invalidObservation,pose,key,110,3));
 assert(profile.reconstruct(weapon,pose,key,111,out));
 // Same known lens at multiple camera headings; rebuild world projection
 // using a NEW camera matrix rather than old world/view pixels.
 for(float yaw:{0.f,.7853981634f,1.5707963268f,3.1415926536f,-1.5707963268f}){
  Vec3 forward{std::cos(yaw),std::sin(yaw),0};
  Vec3 right{forward.y,-forward.x,0};
  CameraPose turned{};turned.eye={0,0,0};turned.forward=forward;turned.right=right;turned.up={0,0,1};
  Matrix4 current{1.08f*right.x,1.08f*right.y,0,0,0,0,1.72f,0,
                  1.00001f*forward.x,1.00001f*forward.y,0,-1,
                  forward.x,forward.y,0,0};
  Matrix4 expected{.74f*right.x,.74f*right.y,0,0,0,0,1.18f,0,
                   1.00001f*forward.x,1.00001f*forward.y,0,-7,
                   forward.x,forward.y,0,0};
  Matrix4 rotated{};assert(profile.reconstruct(current,turned,key,112,rotated));
  auto err=compare(expected,rotated,turned);assert(err.valid==9&&err.xy<.0005f&&err.z<.0001f);
 }
 Matrix4 newFov=weapon;newFov[1]*=.8f;assert(!profile.reconstruct(newFov,pose,key,112,out));
 auto changed=weapon;changed[1]*=.9f;assert(!profile.reconstruct(changed,pose,key,103,out));
 // Log-derived independent camera orientations and positions, not hardcoded runtime coefficients.
 Matrix4 a{.018522f,-1.076676f,-.016619f,-874.676636f,.805292f,-.009660f,1.523361f,-640.088745f,.883911f,.022416f,-.467119f,-683.270569f,.883911f,.022416f,-.467118f,-682.269897f};
 Matrix4 sceneSample{.012680f,-.737074f,-.011377f,-598.788818f,.551289f,-.006613f,1.042867f,-438.193939f,.883917f,.022417f,-.467122f,-689.274780f,.883911f,.022416f,-.467118f,-682.269897f};
 Matrix4 c{.918318f,-.562620f,.000442f,-1078.578491f,.372451f,.609154f,1.568257f,120.727455f,.475602f,.775960f,-.414356f,149.780502f,.475601f,.775959f,-.414356f,150.780365f};
 Matrix4 d{.628665f,-.385160f,.000303f,-738.376587f,.254974f,.417016f,1.073602f,82.647972f,.475605f,.775965f,-.414359f,143.781387f,.475601f,.775959f,-.414356f,150.780365f};
 Projection ap,bp,cp;assert(projection(a,ap)&&projection(sceneSample,bp)&&projection(c,cp));assert(sameProjection(ap,cp));auto replay=rebuild(c,cp,bp);for(size_t i=0;i<16;++i)assert(std::abs(replay[i]-d[i])<.002f);
}
