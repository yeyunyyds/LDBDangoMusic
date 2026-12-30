#include "world_follow_fallback.hpp"
#include <cassert>
#include <utility>
using namespace dango::compat;
int main(){
 for(bool allow:{true,false}){
  auto direct=permissions(false,allow,true,true,true);
  assert(direct.noDepth&&!direct.screen&&!direct.ordinary);
  auto recovery=permissions(true,allow,true,true,true);
  assert(recovery.noDepth==allow&&recovery.screen==allow&&recovery.ordinary==allow);
 }

 auto run=[&](bool demand,bool handled,bool submitted,bool wait,bool nd,bool sc,bool ow,
              Submission n,Submission s,Submission w){
  int calls[3]={};
  const Route route=dispatch(demand,handled,submitted,wait,nd,sc,ow,
   [&]{++calls[0];return n;},[&]{++calls[1];return s;},[&]{++calls[2];return w;});
  return std::pair<Route,int>{route,calls[0]*100+calls[1]*10+calls[2]};
 };
 using S=Submission;using R=Route;
 assert((run(false,false,false,false,true,true,true,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::Idle,0}));
 assert((run(true,true,true,false,true,true,true,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::Primary,0}));
 assert((run(true,true,false,false,true,true,true,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::Uncertain,0}));
 assert((run(true,false,false,true,true,true,true,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::Waiting,0}));
 assert((run(true,false,false,false,true,true,true,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::NoDepthWorld,100}));
 assert((run(true,false,false,false,true,true,true,S::Unavailable,S::Submitted,S::Submitted)==std::pair<R,int>{R::Screen,110}));
 assert((run(true,false,false,false,true,false,true,S::Unavailable,S::Submitted,S::Submitted)==std::pair<R,int>{R::OrdinaryWorld,101}));
 assert((run(true,false,false,false,false,true,true,S::Unavailable,S::Unavailable,S::Submitted)==std::pair<R,int>{R::OrdinaryWorld,11}));
 assert((run(true,false,false,false,false,false,true,S::Unavailable,S::Unavailable,S::Submitted)==std::pair<R,int>{R::OrdinaryWorld,1}));
 assert((run(true,false,false,false,true,true,true,S::Uncertain,S::Submitted,S::Submitted)==std::pair<R,int>{R::Uncertain,100}));
 assert((run(true,false,false,false,true,true,true,S::Unavailable,S::Uncertain,S::Submitted)==std::pair<R,int>{R::Uncertain,110}));
 assert((run(true,false,false,false,true,true,true,S::Unavailable,S::Unavailable,S::Uncertain)==std::pair<R,int>{R::Uncertain,111}));
 assert((run(true,false,false,false,true,true,true,S::Unavailable,S::Unavailable,S::Unavailable)==std::pair<R,int>{R::Unavailable,111}));
 assert((run(true,false,false,false,false,false,false,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::Unavailable,0}));
 // Metadata only: no world geometry; skip L1 and allow L2 immediately.
 assert((run(true,false,false,false,false,true,true,S::Submitted,S::Submitted,S::Submitted)==std::pair<R,int>{R::Screen,10}));
}
