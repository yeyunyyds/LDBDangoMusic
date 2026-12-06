#pragma once
namespace dango::runtime_demand {
struct Input {
 bool enabled=false,metadata=false,lyrics=false,demo=false,world=false;
 bool preview=false,wallPreview=false,followPreview=false,sample=false,menu=false;
 bool autoConfigured=false,manualConfigured=false,continuity=false;
 bool wall=false,roster=false,cinematic=false,external=false,inventory=false,diagnostic=false;
};
struct Source {bool camera=false,automatic=false,manual=false,wall=false,roster=false,cinematic=false;};
inline Source select(const Input& i) noexcept {
 Source d;
 const bool followPixels=(i.enabled&&(i.lyrics||i.sample))||i.followPreview;
 d.automatic=i.enabled&&i.autoConfigured&&followPixels;
 d.manual=i.manualConfigured&&(followPixels||i.menu||i.continuity);
 d.wall=i.wall;d.roster=i.roster;d.cinematic=i.cinematic;
 d.camera=d.automatic||d.manual||d.wall||d.roster||d.cinematic||i.external||
   i.inventory||i.wallPreview||i.followPreview||
   (i.world&&(i.preview||(i.enabled&&(i.demo||i.metadata))))||i.diagnostic;
 return d;
}
// The AFK lease must still poll while native/user owns the camera; only
// skip matrix capture between polls, never while external motion is active.
inline bool externalFrame(bool armed,bool active,unsigned long long now,unsigned long long due) noexcept {
 return active||(armed&&now>=due);
}
struct IdleInput {
 bool previouslyIdle=false,resetPending=false,preview=false,menu=false;
 bool settingsChanged=false,followChanged=false,notice=false,enabled=false;
 bool demo=false,sample=false,fixedWall=false,diagnostic=false,metadata=false;
};
inline bool skipPresent(const IdleInput& i) noexcept {
 if(!i.previouslyIdle||i.resetPending||i.preview||i.menu||i.settingsChanged||i.followChanged||i.notice)return false;
 return !i.enabled||!(i.demo||i.sample||i.fixedWall||i.diagnostic||i.metadata);
}
inline bool wallFrame(bool enabled,bool wasEnabled,bool fixed,bool lyrics,bool diagnostic,bool pending,bool liveTokens,bool key) noexcept {
 return enabled?(fixed||lyrics||diagnostic||pending||liveTokens||key):wasEnabled;
}
}
