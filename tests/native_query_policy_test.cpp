#include "native_query_policy.hpp"
#include <cassert>
using namespace dango;
int main(){
 native_query::BatchRegion p;
 for(unsigned i=0;i<7;++i){p.observe({0,0,0},{100,float(i),0},5);assert(!p.ready());}
 p.observe({0,0,0},{100,8,0},5);assert(p.ready());
 assert(p.contains({0,0,0},{110,12,0},5));
 assert(!p.contains({0,0,0},{1500,0,0},5));
 native_query::BatchRegion huge;huge.observe({0,0,0},{3000,0,0},5);assert(huge.rejected&&!huge.ready());
 native_query::SpatialGate gate;gate.begin(1);assert(gate.audit(100));
 gate.checked(100,0,0);assert(gate.audit(101));
 gate.checked(200,4,0);assert(gate.trusted&&!gate.audit(5199)&&gate.audit(5200));
 gate.begin(2);assert(!gate.trusted&&gate.audit(6000));gate.checked(6000,4,1);assert(gate.disabled&&!gate.trusted);
 gate.begin(3);assert(gate.disabled);
}
