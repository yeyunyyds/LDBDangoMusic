#pragma once
#include <cstdint>
namespace dango::compat {
// No drawing during recovery probes unless this frame owns the early output.
// A successful early probe already owns the frame; never draw a second copy.
struct Recovery {
 static constexpr uint64_t grace=500,retry=1000,stable=1000;
 bool degraded=false,probing=false,missing=false;
 uint64_t missingAt=0,nextProbe=0,recoveryAt=0,last=0;
 void reset(){*this=Recovery{};}
 bool observe(uint64_t tick,bool requested,bool demand,bool attempted,bool submitted,bool unsafe){
  if(tick<last)reset();last=tick;
  if(!requested||!demand){reset();return !requested&&demand;}
  if(unsafe){degraded=true;probing=false;nextProbe=tick+retry;return true;}
  if(submitted){
   missing=false;
   if(degraded&&!probing){probing=true;recoveryAt=tick;}
   if(probing&&tick-recoveryAt>=stable){degraded=false;probing=false;}
   return false;
  }
  if(degraded){
   if(attempted||probing){nextProbe=tick+retry;probing=false;}
   return true;
  }
  if(!missing){missing=true;missingAt=tick;}
  if(tick-missingAt<grace)return false;
  degraded=true;nextProbe=tick+retry;return true;
 }
 bool arm(uint64_t tick,bool requested,bool demand,bool unsafe)const{
  return requested&&demand&&!unsafe&&(!degraded||probing||tick>=nextProbe);
 }
};
}
