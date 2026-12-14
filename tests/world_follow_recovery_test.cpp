#include "world_follow_recovery.hpp"
#include <cassert>
using dango::compat::Recovery;
int main(){
 Recovery r;
 assert(!r.observe(10,true,true,false,false,false));
 assert(!r.observe(509,true,true,true,false,false));
 assert(r.observe(510,true,true,true,false,false));
 assert(!r.arm(1509,true,true,false)&&r.arm(1510,true,true,false));
 assert(r.observe(1511,true,true,true,false,false));
 assert(!r.arm(2510,true,true,false)&&r.arm(2511,true,true,false));
 assert(!r.observe(2512,true,true,true,true,false)&&r.probing);
 assert(r.arm(2512,true,true,false));
 assert(!r.observe(3512,true,true,true,true,false)&&!r.degraded);
 assert(r.observe(3513,false,true,false,false,false));
 assert(!r.arm(3513,false,true,false));
 assert(!r.observe(3514,true,false,false,false,false));
 assert(r.observe(3515,true,true,true,false,true));
 assert(!r.arm(9999,true,true,true));
 r.reset();assert(!r.observe(100,true,true,true,true,false));
}
