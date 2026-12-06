#include "cinematic_capture_cache.hpp"
#include <cassert>
#include <iostream>
int main(){
 dango::cinematic::ExcludedClasses<4> c;c.begin(3);
 assert(!c.excludes(1,5,10,20,100));c.remember(1,5,10,20,100);
 assert(c.excludes(1,5,10,20,1099));
 assert(!c.excludes(1,5,10,20,1100));
 assert(!c.excludes(1,5,10,20,99));
 assert(!c.excludes(1,6,10,20,200));assert(!c.excludes(1,5,11,20,200));assert(!c.excludes(1,5,10,21,200));
 c.begin(3);assert(c.excludes(1,5,10,20,200));c.begin(4);assert(!c.excludes(1,5,10,20,200));
 c.remember(1,5,10,20,200);c.forget(1);assert(!c.excludes(1,5,10,20,300));
 c.remember(5,5,10,20,200);assert(!c.excludes(5,5,10,20,300));
 std::cout<<"Passed: AFK excluded-class cache expiry, full identity, epoch and empty-slot invalidation\n";
}
