#include "source_query_experiments.hpp"
#include "source_query_stats.hpp"
#include <cassert>
#include <iostream>
using namespace dango;
struct Fake {
 unsigned opens=0,closes=0,cachedCalls=0;bool wrong=false;
 bool open(query_experiment::Region){++opens;return true;}
 void close(){++closes;}
 bool direct(Vec3 a,Vec3 b,float,unsigned,trace::Result& out){out={};out.start=a;out.end=b;return true;}
 bool cached(Vec3 a,Vec3 b,float r,unsigned m,trace::Result& out){++cachedCalls;direct(a,b,r,m,out);if(wrong)out.fraction=.5f;return true;}
};
int main(){
 using namespace query_experiment;
 Region r{{-100,-100,-100},{100,100,100}};
 assert(r.valid()&&r.contains({},{95,0,0},5)&&!r.contains({},{96,0,0},5));
 assert((!Region{{},{3000,1,1}}.valid()));
 Fake f;trace::Result hit;
 {ShadowBatch<Fake> b(f,r);assert(b.query({},{50,0,0},5,1,hit));assert(b.query({},{101,0,0},0,1,hit));assert(b.report.compared==1&&b.report.outside==1);
 f.wrong=true;assert(b.query({},{50,0,0},0,1,hit)&&hit.fraction==1);assert(b.report.mismatch==1);
 assert(b.query({},{25,0,0},0,1,hit));assert(f.cachedCalls==2);}
 assert(f.opens==1&&f.closes==1);
 auto coverage=compareCoverage({0x1001,0x2002,0x2002},{0x1001,0x3002,0x1001,0xffffffffu});
 assert(coverage.expected==2&&coverage.found==1&&coverage.missing==1);
 assert(compareCoverage({1,2},{2,1,3}).missing==0);
 {query_stats::Scope s;assert(query_stats::active==&s.data);s.data.physical=2;
 {query_stats::Scope t;t.data.optical=5;s.data.add(t.data);}
 assert(query_stats::active==&s.data&&s.data.traces()==7);}
 assert(query_stats::active==nullptr);
 std::cout<<"Passed: bounded batch shadow, hull region, mismatch fallback, scoped lifetime, handle coverage and query accounting\n";
}
