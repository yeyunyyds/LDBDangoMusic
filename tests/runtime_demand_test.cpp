#include "runtime_demand.hpp"
#include <cassert>
using namespace dango::runtime_demand;
int main(){
 assert(!externalFrame(true,false,999,1000));assert(externalFrame(true,false,1000,1000));assert(externalFrame(true,true,999,1000));assert(!externalFrame(false,false,1000,1000));
 Input i;i.enabled=true;i.world=true;i.autoConfigured=true;i.manualConfigured=true;
 assert(!select(i).camera&&!select(i).automatic&&!select(i).manual);
 i.metadata=true;assert(select(i).camera&&!select(i).automatic);
 i.lyrics=true;assert(select(i).camera&&select(i).automatic&&select(i).manual);
 i.world=false;i.autoConfigured=i.manualConfigured=false;assert(!select(i).camera);
 i.lyrics=i.metadata=false;i.autoConfigured=i.manualConfigured=true;
 i.menu=true;assert(select(i).manual&&!select(i).automatic);
 i.menu=false;i.continuity=true;assert(select(i).manual&&!select(i).automatic);
 i.continuity=false;i.followPreview=true;assert(select(i).camera&&select(i).automatic&&select(i).manual);
 i.followPreview=false;i.sample=true;assert(select(i).manual&&select(i).automatic);
 i.sample=false;i.wall=true;assert(select(i).camera&&select(i).wall);
 i.wall=false;i.roster=true;assert(select(i).camera&&select(i).roster);
 i.roster=false;i.cinematic=true;assert(select(i).camera&&select(i).cinematic);
 i.cinematic=false;i.external=true;assert(select(i).camera);
 i.external=false;i.inventory=true;assert(select(i).camera);
 i.inventory=false;i.diagnostic=true;assert(select(i).camera);
 i.diagnostic=false;i.wallPreview=true;assert(select(i).camera);
 i.wallPreview=false;i.world=true;i.preview=true;assert(select(i).camera);
 i.preview=false;i.enabled=false;i.lyrics=i.metadata=true;assert(!select(i).camera);
 IdleInput p;p.enabled=true;assert(!skipPresent(p));p.previouslyIdle=true;assert(skipPresent(p));
 p.metadata=true;assert(!skipPresent(p));p.metadata=false;
 p.preview=true;assert(!skipPresent(p));p.preview=false;
 p.menu=true;assert(!skipPresent(p));p.menu=false;
 p.settingsChanged=true;assert(!skipPresent(p));p.settingsChanged=false;
 p.followChanged=true;assert(!skipPresent(p));p.followChanged=false;
 p.resetPending=true;assert(!skipPresent(p));p.resetPending=false;
 p.notice=true;assert(!skipPresent(p));p.notice=false;
 p.fixedWall=true;assert(!skipPresent(p));p.fixedWall=false;
 p.sample=true;assert(!skipPresent(p));p.sample=false;
 p.demo=true;assert(!skipPresent(p));p.demo=false;
 p.diagnostic=true;assert(!skipPresent(p));p.diagnostic=false;assert(skipPresent(p));
 assert(!wallFrame(true,true,false,false,false,false,false,false));
 assert(wallFrame(true,true,true,false,false,false,false,false));
 assert(wallFrame(true,true,false,true,false,false,false,false));
 assert(wallFrame(true,true,false,false,true,false,false,false));
 assert(wallFrame(true,true,false,false,false,true,false,false));
 assert(wallFrame(true,true,false,false,false,false,true,false));
 assert(wallFrame(true,true,false,false,false,false,false,true));
 assert(wallFrame(false,true,false,false,false,false,false,false));
 assert(!wallFrame(false,false,false,false,false,false,false,false));
}
