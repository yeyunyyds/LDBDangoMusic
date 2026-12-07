#include "depth_calibration_policy.hpp"
#include <cassert>
using namespace dango;
int main(){
 using namespace depth_calibration;
 assert(next(0)==1&&next(3)==0&&distance(1)==100&&distance(2)==250&&distance(3)==500);
 uint32_t code[32]{};code[0]=0xfffe0300;code[1]=(20u<<16)|0xfffe;code[2]=0x42415443;
 auto* b=reinterpret_cast<unsigned char*>(code+3);
 auto w32=[&](size_t off,uint32_t n){std::memcpy(b+off,&n,4);};auto w16=[&](size_t off,uint16_t n){std::memcpy(b+off,&n,2);};
 w32(0,28);w32(12,1);w32(16,28);w32(28,48);w16(32,2);w16(34,8);w16(36,4);std::memcpy(b+48,"cViewProj",10);
 assert(registerOf(code,32)==8);assert(registerOf(code,5)==-1);
 w16(36,3);assert(registerOf(code,32)==-1);w16(36,4);b[48]='x';assert(registerOf(code,32)==-1);
 Matrix4 m{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};assert(same(m,transpose(transpose(m))));assert(!same(m,transpose(m)));
}
