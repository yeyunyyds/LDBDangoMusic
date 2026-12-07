#include "native_world_policy.hpp"
#include <cassert>
using namespace dango;
int main(){
 using namespace native_world;
 CameraPose pose{{100,200,300},{1,0,0},{0,-1,0},{0,0,1}};
 Quad q;assert(makeQuad(pose,250,q));
 for(auto v:q.vertices)assert(std::abs(v.x-350)<.001f);
 assert(q.vertices[0].y>q.vertices[3].y&&q.vertices[0].z>q.vertices[1].z);
 pose.forward={0,1,0};pose.right={1,0,0};
 assert(makeQuad(pose,64,q));for(auto v:q.vertices)assert(std::abs(v.y-264)<.001f);
 pose.forward={0,0,0};assert(!makeQuad(pose,64,q));assert(!makeQuad(pose,0,q));
 assert(nextMode(0)==1&&nextMode(1)==2&&nextMode(2)==3&&nextMode(3)==4&&nextMode(4)==5&&nextMode(5)==0);
 assert(probeDistance(1)==64&&probeDistance(2)==250&&probeDistance(3)==64&&probeDistance(4)==250&&probeDistance(5)==250&&probeDistance(0)==0);
 assert(probeDepth(1)&&probeDepth(2)&&!probeDepth(3)&&probeDepth(4));
 assert(primaryRect(0,0,1920,1080,1920,1080));assert(!primaryRect(0,0,512,512,1920,1080));assert(!primaryRect(1,0,1920,1080,1920,1080));
}
