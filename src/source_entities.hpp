#pragma once
#include "build_features.hpp"
#include "source_camera.hpp"
#include "source_entity_contract.hpp"
#include "source_entity_profile.hpp"
#include "source_entity_binding.hpp"
#include "entity_inventory.hpp"
#include "cinematic_capture_cache.hpp"
#include "source_query_stats.hpp"
#include "native_query_runtime.hpp"
#include "entity_follow.hpp"
#include "gnome_follow.hpp"
#include "json.hpp"
#include <filesystem>
#include <fstream>
#include <map>
namespace source_entities {
using namespace dango;
namespace wire=dango::entitywire;
using Record=dango::inventory::Record;using Frame=dango::inventory::Frame;
inline std::atomic<bool> browseRequested{false},autoRequested{false},cinematicRequested{false};
inline std::shared_ptr<const dango::inventory::FollowRequest> followRequest=std::make_shared<dango::inventory::FollowRequest>();
inline std::shared_ptr<const Frame> followSnapshot=std::make_shared<Frame>();
inline std::shared_ptr<const inventory::FollowRequest> automaticRequest=std::make_shared<inventory::FollowRequest>();
inline std::shared_ptr<const Frame> automaticSnapshot=std::make_shared<Frame>();
inline uint64_t nextAutomatic=0;
inline uint64_t nextFollow=0,nextGnomeScan=0;inline dango::follow::GnomeBridge gnomeBridge;
inline std::shared_ptr<const Frame> snapshot=std::make_shared<Frame>();
inline std::atomic<bool> enabled{false},dumpRequested{false},resetRequested{false};
inline void* list=nullptr;inline void* modelInfo=nullptr;inline bool bound=false,faulted=false,wasEnabled=false;
inline bool modelReady=false;inline std::vector<std::string> bindingChecks;
inline uint32_t epoch=0;inline uint64_t nextCapture=0;inline std::atomic<uint64_t> fileFrames{0};
struct Reader {
 bool read(uint32_t address,void* out,size_t size)const{SIZE_T got=0;return address&&size<=256*1024&&uint64_t(address)+size<=0x100000000ull&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(address)),out,size,&got)&&got==size;}
};
inline Reader reader;
struct ClassInfo {std::string name;int id=-1;wire::Fields fields;bool schema=false;};
inline std::map<uint32_t,ClassInfo> classes;inline std::map<int,std::string> models;
inline cinematic::ExcludedClasses<profile::MaxNetworked> cinematicExcluded;
inline void publish(Frame frame){std::atomic_store(&snapshot,std::make_shared<const Frame>(std::move(frame)));}
inline void log(const std::string& text){source_camera::log("Entity inventory: "+text);}
template<size_t N> bool bytes(HMODULE module,uint32_t rva,const uint8_t(&wanted)[N]){uint8_t actual[N];return reader.read(uint32_t(reinterpret_cast<uintptr_t>(module))+rva,actual,N)&&!std::memcmp(actual,wanted,N);}
inline bool connect(){
 using namespace source_camera;bindingChecks.clear();modelReady=false;
 auto fail=[&](const std::string& why){bindingChecks.push_back(why);return false;};
 if(!hooked||!clientModule||!engineModule)return fail("Source camera/modules unavailable");
 if(!matchesImage(clientModule,ClientTimestamp,ClientImageSize,"entity client.dll")||!matchesImage(engineModule,EngineTimestamp,EngineImageSize,"entity engine.dll"))return fail("Client/engine image identity mismatch");
 using Factory=void*(__cdecl*)(const char*,int*);auto cf=reinterpret_cast<Factory>(GetProcAddress(clientModule,"CreateInterface"));auto ef=reinterpret_cast<Factory>(GetProcAddress(engineModule,"CreateInterface"));if(!cf)return fail("Client CreateInterface export unavailable");
 list=cf("VClientEntityList003",nullptr);modelInfo=ef?ef("VModelInfoClient004",nullptr):nullptr;
 auto client=uint32_t(reinterpret_cast<uintptr_t>(clientModule)),engine=uint32_t(reinterpret_cast<uintptr_t>(engineModule));
 auto raw=wire::inspectBinding(reader,"entity-list",uint32_t(reinterpret_cast<uintptr_t>(list)),client,profile::Object,profile::Vtable,profile::Methods);
 bindingChecks=raw.details;
 if(!raw.layout())return false;
 if(!bytes(clientModule,profile::Methods[6],profile::HighestCode))return fail("Entity highest-index code fingerprint mismatch");
 if(!bytes(clientModule,profile::Methods[2],profile::HandleCode))return fail("Entity handle-layout code fingerprint mismatch");
 bindingChecks.push_back(raw.details.empty()?"Entity raw layout verified; no entity-list virtual calls":"Uncalled entity-list virtual targets differ; using verified raw layout without virtual calls");
 auto model=wire::inspectBinding(reader,"model-info",uint32_t(reinterpret_cast<uintptr_t>(modelInfo)),engine,profile::ModelObject,profile::ModelVtable,profile::ModelMethods);
 bindingChecks.insert(bindingChecks.end(),model.details.begin(),model.details.end());
 constexpr uint32_t used=(1u<<1)|(1u<<3);
 bool modelCode=bytes(engineModule,profile::ModelMethods[1],profile::ModelCode),nameCode=bytes(engineModule,profile::ModelMethods[3],profile::NameCode);
 if(!modelCode)bindingChecks.push_back("Model GetModel code fingerprint mismatch");if(!nameCode)bindingChecks.push_back("Model GetModelName code fingerprint mismatch");
 modelReady=model.callable(used)&&modelCode&&nameCode&&executable(reinterpret_cast<void*>(uintptr_t(engine+profile::ModelMethods[1])))&&executable(reinterpret_cast<void*>(uintptr_t(engine+profile::ModelMethods[3])));
 bindingChecks.push_back(modelReady?"Model lookup methods verified":"Model lookup unavailable; raw entity inventory remains enabled (no model virtual calls)");
 return true;
}
inline bool modelBinding(){
 if(!modelReady)return false;auto module=source_camera::engineModule;auto base=uint32_t(reinterpret_cast<uintptr_t>(module));
 auto check=wire::inspectBinding(reader,"model-info",uint32_t(reinterpret_cast<uintptr_t>(modelInfo)),base,profile::ModelObject,profile::ModelVtable,profile::ModelMethods);
 return check.callable((1u<<1)|(1u<<3))&&bytes(module,profile::ModelMethods[1],profile::ModelCode)&&bytes(module,profile::ModelMethods[3],profile::NameCode);
}

inline bool method(uint32_t object,unsigned slot,uint32_t& function){uint32_t vt;return wire::load(reader,object,vt)&&source_camera::owns(reinterpret_cast<void*>(uintptr_t(vt)),source_camera::clientModule)&&wire::load(reader,vt+slot*4,function)&&source_camera::owns(reinterpret_cast<void*>(uintptr_t(function)),source_camera::clientModule)&&source_camera::executable(reinterpret_cast<void*>(uintptr_t(function)));}
inline std::optional<uint32_t> classAddress(uint32_t networkable){uint32_t fn;if(!method(networkable,profile::ClassSlot,fn))return {};return wire::addressGetter(reader,fn,networkable);}
inline ClassInfo readClass(uint32_t address){
 ClassInfo out;wire::ClientClass c;if(!source_camera::owns(reinterpret_cast<void*>(uintptr_t(address)),source_camera::clientModule)||!wire::load(reader,address,c))return out;
 out.name=wire::text(reader,c.name);if(!wire::className(out.name)||c.id<0||c.id>4096){out.name.clear();return out;}out.id=c.id;out.schema=wire::fields(reader,c.table,out.fields);return out;
}
template<class T> std::optional<T> field(uint32_t base,const ClassInfo& c,const char* name,int type){auto it=c.fields.find(name);if(!c.schema||it==c.fields.end()||it->second.type!=type||uint64_t(base)+it->second.offset+sizeof(T)>0x100000000ull)return {};T value;if(!wire::load(reader,base+it->second.offset,value))return {};return value;}
inline std::optional<Vec3> vectorField(uint32_t base,const ClassInfo& c,const char* name){auto v=field<Vec3>(base,c,name,2);if(!v||!std::isfinite(v->x)||!std::isfinite(v->y)||!std::isfinite(v->z)||std::max({std::abs(v->x),std::abs(v->y),std::abs(v->z)})>1000000)return {};return v;}
inline std::string modelName(int index){
 if(!modelReady||index<=0||index>=4096)return {};auto known=models.find(index);if(known!=models.end())return known->second;
 // Only these two profiled engine read-only virtuals are dispatched. Entity
 // virtuals are decoded as tiny getters; unknown forms are not called.
 using GetModel=void*(__thiscall*)(void*,int);using Name=const char*(__thiscall*)(void*,const void*);
 if(!modelBinding()){modelReady=false;bindingChecks.push_back("Model profile changed; model lookup disabled without stopping raw entity inventory");log(bindingChecks.back());return {};}
 auto vt=*reinterpret_cast<void***>(modelInfo);auto model=reinterpret_cast<GetModel>(vt[1])(modelInfo,index);std::string name;
 if(model&&source_camera::readable(model,4)){auto ptr=reinterpret_cast<Name>(vt[3])(modelInfo,model);name=wire::text(reader,uint32_t(reinterpret_cast<uintptr_t>(ptr)),260);}
 if(!name.empty())models[index]=name;return name;
}
inline void getterHint(Frame& frame,const char* kind,uint32_t fn){
 if(!fn||frame.getterHints.size()>=16||!source_camera::owns(reinterpret_cast<void*>(uintptr_t(fn)),source_camera::clientModule))return;uint8_t code[12];if(!reader.read(fn,code,sizeof(code)))return;char prefix[96];std::snprintf(prefix,sizeof(prefix),"%s client+0x%x bytes=",kind,fn-uint32_t(reinterpret_cast<uintptr_t>(source_camera::clientModule)));std::string hint=prefix;const char* digits="0123456789abcdef";for(auto c:code){hint+=digits[c>>4];hint+=digits[c&15];}if(std::find(frame.getterHints.begin(),frame.getterHints.end(),hint)==frame.getterHints.end())frame.getterHints.push_back(std::move(hint));
}
inline std::optional<Record> readRecord(unsigned i,const wire::Entry& entry,uint32_t net,Frame& frame,bool cinematicOnly=false,bool* excludedClass=nullptr){
 ++frame.occupied;auto h=wire::handle(i,entry.serial);if(!h)return {};Record r;r.index=i;r.serial=entry.serial;r.handle=*h;
 auto cls=classAddress(net);if(!cls){++frame.unknownClass;uint32_t getter=0;if(method(net,profile::ClassSlot,getter))getterHint(frame,"class",getter);return {};}auto it=classes.find(*cls);if(it==classes.end())it=classes.emplace(*cls,readClass(*cls)).first;const auto& info=it->second;if(info.name.empty()){++frame.unknownClass;return {};}if(cinematicOnly&&!inventory::cinematicClass(info.name)){if(excludedClass)*excludedClass=true;return {};}r.className=info.name;r.classId=info.id;
 uint32_t fn;if(method(net,profile::DormantSlot,fn))r.dormant=wire::byteGetter(reader,fn,net);
 // The cached IsDormant bit is only a diagnostic comparison, not authority.
 uint32_t base=0,dataGetter=0;if(method(net,profile::DataBaseSlot,dataGetter)){auto b=wire::addressGetter(reader,dataGetter,net);if(b&&*b==entry.entity)base=*b;}
 if(!base){++frame.unknownBase;getterHint(frame,"data_base",dataGetter);}else if(!info.schema)++frame.unknownTables;else{
 if(!cinematicOnly){r.worldModelIndex=field<int>(base,info,"m_iWorldModelIndex",0);auto carry=field<uint8_t>(base,info,"m_isCarryable",0);if(carry&&*carry<=1)r.isCarryable=*carry!=0;r.effects=field<int>(base,info,"m_fEffects",0);}
 r.networkOrigin=vectorField(base,info,"m_vecOrigin");r.networkAngles=vectorField(base,info,"m_angRotation");r.team=field<int>(base,info,"m_iTeamNum",0);r.zombieClass=field<int>(base,info,"m_zombieClass",0);r.character=field<int>(base,info,"m_survivorCharacter",0);r.health=field<int>(base,info,"m_iHealth",0);r.lifeState=field<uint8_t>(base,info,"m_lifeState",0);
 if(cinematicOnly){
  r.observerTarget=field<uint32_t>(base,info,"m_hObserverTarget",0);
  auto pitch=field<float>(base,info,"m_angEyeAngles[0]",1),yaw=field<float>(base,info,"m_angEyeAngles[1]",1);
  if(pitch&&yaw&&std::isfinite(*pitch)&&std::isfinite(*yaw))r.aimAngles=Vec3{*pitch,*yaw,0};
  auto ghost=field<uint8_t>(base,info,"m_isGhost",0),incap=field<uint8_t>(base,info,"m_isIncapacitated",0);
  if(ghost&&*ghost<=1)r.ghost=*ghost!=0;
  if(incap&&*incap<=1)r.incapacitated=*incap!=0;
  for(const char* name:{"m_pounceAttacker","m_tongueOwner","m_jockeyAttacker","m_pummelAttacker","m_carryAttacker"}){auto h=field<uint32_t>(base,info,name,0);if(h&&*h&&*h!=0xffffffffu){r.controlAttacker=*h;break;}}
  return r;
 }
 auto index=field<int16_t>(base,info,"m_nModelIndex",0);if(index){r.modelIndex=int(*index);r.modelName=modelName(*index);}
 r.parent=field<uint32_t>(base,info,"moveparent",0);r.parentAttachment=field<uint8_t>(base,info,"m_iParentAttachment",0);r.owner=field<uint32_t>(base,info,"m_hOwnerEntity",0);r.weaponOwner=field<uint32_t>(base,info,"m_hOwner",0);r.activeWeapon=field<uint32_t>(base,info,"m_hActiveWeapon",0);r.viewModel=field<uint32_t>(base,info,"m_hViewModel[0]",0);r.observerTarget=field<uint32_t>(base,info,"m_hObserverTarget",0);
 }return r;
}
inline bool prepare(const GameCameraFrame& camera,Frame& frame){
 frame.epoch=camera.epoch;frame.tick=camera.tick;frame.bindingChecks=bindingChecks;frame.modelLookup=modelReady;
 if(!camera.active){frame.status="Waiting for active Source camera";return false;}
 if(faulted){frame.status="Entity ABI/profile mismatch; toggle diagnostics to retry";return false;}
 if(!bound){bound=connect();frame.bindingChecks=bindingChecks;frame.modelLookup=modelReady;log("Diagnostic build 10 binding checks");for(auto& detail:bindingChecks)log(detail);if(!bound){faulted=true;frame.status="Entity ABI/profile mismatch; see binding_checks";log(frame.status);return false;}log("Bound verified raw entity list; model lookup="+std::string(modelReady?"available":"unavailable"));}
 return true;
}
inline void capture(const GameCameraFrame& camera){
 Frame frame;if(!prepare(camera,frame)){publish(std::move(frame));return;}
 uint32_t object=uint32_t(reinterpret_cast<uintptr_t>(list));int highest=-1;
 if(!wire::load(reader,object+profile::HighestOffset,highest)||highest< -1||highest>=4096){faulted=true;frame.status="Entity highest-index validation failed";publish(std::move(frame));return;}
 std::array<wire::Entry,profile::MaxNetworked> entries{};struct Cache {uint32_t networkable;uint16_t dormant,padding;};std::array<Cache,profile::MaxNetworked> cache{};
 uint32_t entryBase=uint32_t(int64_t(object)+profile::EntryBaseDelta);
 if(!reader.read(entryBase,entries.data(),sizeof(entries))||!reader.read(object+profile::CacheOffset,cache.data(),sizeof(cache))){faulted=true;frame.status="Entity list memory unavailable";publish(std::move(frame));return;}
 for(unsigned i=0;i<unsigned(std::min(highest+1,int(profile::MaxNetworked)));++i){auto entry=entries[i];auto net=cache[i].networkable;if(!entry.entity||!net)continue;auto record=readRecord(i,entry,net,frame);if(record)frame.records.push_back(std::move(*record));}
 frame.bindingChecks=bindingChecks;frame.modelLookup=modelReady;frame.status="Network inventory: "+std::to_string(frame.records.size())+" objects; position source=network properties; not render poses";publish(std::move(frame));
}
inline Frame captureSelected(const GameCameraFrame& camera,const inventory::FollowRequest& request,uint32_t trackedHandle){
 Frame f;f.epoch=camera.epoch;f.tick=camera.tick;
 if(request.epoch!=camera.epoch||!prepare(camera,f))return f;
 auto object=uint32_t(reinterpret_cast<uintptr_t>(list));std::set<uint32_t> seen;std::vector<uint32_t> pending{trackedHandle};
 // Read only the target, its parents, and (for carry items) its owners. Owner
 // active-weapon state distinguishes holding from a retained thrower field.
 for(size_t cursor=0;cursor<pending.size()&&cursor<32;++cursor){auto handle=pending[cursor];if(handle==0xffffffffu||!seen.insert(handle).second)continue;unsigned index=handle&4095;if(index>=profile::MaxNetworked)continue;
 wire::Entry entry;uint32_t net=0;auto entries=uint32_t(int64_t(object)+profile::EntryBaseDelta);
 if(!wire::load(reader,entries+index*sizeof(wire::Entry),entry)||entry.serial!=(handle>>12)||!entry.entity||!wire::load(reader,object+profile::CacheOffset+index*8,net)||!net)continue;
 auto record=readRecord(index,entry,net,f);if(!record)continue;
 auto append=[&](const std::optional<uint32_t>& h){if(h&&*h!=0xffffffffu&&pending.size()<32)pending.push_back(*h);};append(record->parent);
 if(handle==trackedHandle&&dango::follow::carryable(*record)){append(record->owner);append(record->weaponOwner);}
 f.records.push_back(std::move(*record));
 }
 return f;
}
// AFK-only class-filtered capture. No diagnostic publication or model lookup.
inline Frame captureCinematic(const GameCameraFrame& camera,std::optional<Vec3> spatialCenter={}){
 Frame f;if(!prepare(camera,f))return f;
 auto object=uint32_t(reinterpret_cast<uintptr_t>(list));
 int highest=-1;if(!wire::load(reader,object+profile::HighestOffset,highest)||highest< -1||highest>=4096)return f;
 std::array<wire::Entry,profile::MaxNetworked> entries{};
 struct Cache {uint32_t networkable;uint16_t dormant,padding;};
 std::array<Cache,profile::MaxNetworked> cache{};
 auto entryBase=uint32_t(int64_t(object)+profile::EntryBaseDelta);
 const unsigned count=unsigned(std::min(highest+1,int(profile::MaxNetworked)));
 if(!count)return f;
 if(!reader.read(entryBase,entries.data(),count*sizeof(entries[0]))||!reader.read(object+profile::CacheOffset,cache.data(),count*sizeof(cache[0])))return f;
 cinematicExcluded.begin(camera.epoch);
 auto* stats=query_stats::active;if(stats){++stats->scans;stats->slots+=count-1;}
 auto& gate=source_native_queries::spatialGate;gate.begin(camera.epoch);
 source_native_queries::SpatialCollector nearby;
 const bool spatial=spatialCenter&&source_native_queries::spatialCollect(*spatialCenter,nearby);
 const bool audit=spatial&&(nearby.count==0||gate.audit(camera.tick));
 const bool filtered=spatial&&!audit;
 if(stats&&audit)++stats->spatialAudits;
 for(unsigned i=1;i<count&&f.records.size()<128;++i){
  if(!entries[i].entity||!cache[i].networkable){cinematicExcluded.forget(i);continue;}
  auto handle=wire::handle(i,entries[i].serial);if(!handle)continue;
  if(cinematicExcluded.excludes(i,*handle,entries[i].entity,cache[i].networkable,camera.tick)){if(stats)++stats->skipped;continue;}
  // A's negative cache remains the first cheap rejection. D narrows the
  // remaining candidates before class/property reads. Keep player slots as
  // a conservative exception and preserve original slot order/serial checks.
  if(filtered&&i>64&&!source_native_queries::spatialContains(nearby,entries[i].entity)){if(stats)++stats->spatialFiltered;continue;}
  if(stats)++stats->classified;
  bool excluded=false;
  auto record=readRecord(i,entries[i],cache[i].networkable,f,true,&excluded);
  if(excluded)cinematicExcluded.remember(i,*handle,entries[i].entity,cache[i].networkable,camera.tick);
  else cinematicExcluded.forget(i);
  if(record){if(stats)++stats->records;f.records.push_back(std::move(*record));}
 }
 if(audit){
  unsigned expected=0,missing=0;
  for(const auto& record:f.records){
   if(!record.networkOrigin||!wall::finite(*record.networkOrigin)||!record.dormant||*record.dormant||!record.health||*record.health<=0||!record.lifeState||*record.lifeState!=0)continue;
   const bool survivor=record.team.value_or(0)==2;
   if(!survivor&&record.ghost.value_or(false))continue;
   if(length(*record.networkOrigin+Vec3{0,0,38}-*spatialCenter)>=(survivor?650.f:1400.f))continue;
   ++expected;
   if(!source_native_queries::spatialContains(nearby,entries[record.index].entity))++missing;
  }
  const bool wasTrusted=gate.trusted;gate.checked(camera.tick,expected,missing);
  if(missing)log("Native spatial active: coverage mismatch "+std::to_string(missing)+"/"+std::to_string(expected)+"; using full scan");
  else if(!wasTrusted&&gate.trusted)log("Native spatial active: coverage verified "+std::to_string(expected)+"; using regional candidates");
 }
 return f;
}
// Bounded player-only inventory for survivor takeover / spectator transitions.
inline Frame capturePlayers(const GameCameraFrame& camera,unsigned count){
 Frame f;f.epoch=camera.epoch;f.tick=camera.tick;if(!prepare(camera,f))return f;
 auto object=uint32_t(reinterpret_cast<uintptr_t>(list)),entries=uint32_t(int64_t(object)+profile::EntryBaseDelta);
 for(unsigned index=1;index<=std::min(count,64u)&&index<profile::MaxNetworked;++index){
  wire::Entry entry;uint32_t net=0;
  if(!wire::load(reader,entries+index*sizeof(wire::Entry),entry)||!entry.entity||!wire::load(reader,object+profile::CacheOffset+index*8,net)||!net)continue;
  auto record=readRecord(index,entry,net,f,true);if(record)f.records.push_back(std::move(*record));
 }
 return f;
}
inline Frame captureLocal(const GameCameraFrame& camera,unsigned index,std::optional<uint32_t> expectedHandle={}){
 Frame f;f.epoch=camera.epoch;f.tick=camera.tick;
 if(index>=profile::MaxNetworked||!prepare(camera,f))return f;
 auto object=uint32_t(reinterpret_cast<uintptr_t>(list));wire::Entry entry;
 auto entries=uint32_t(int64_t(object)+profile::EntryBaseDelta);
 uint32_t net=0;
 if(!wire::load(reader,entries+index*sizeof(wire::Entry),entry)||!entry.entity||!wire::load(reader,object+profile::CacheOffset+index*8,net)||!net)return f;
 auto actual=wire::handle(index,entry.serial);if(!actual||(expectedHandle&&*actual!=*expectedHandle))return f;
 auto record=readRecord(index,entry,net,f,true);if(record)f.records.push_back(std::move(*record));
 return f;
}
inline void captureFollow(const GameCameraFrame& camera,const inventory::FollowRequest& request){
 gnomeBridge.begin(request);auto f=captureSelected(camera,request,gnomeBridge.current);
 auto finish=[&](){f.bindingChecks=bindingChecks;f.modelLookup=modelReady;std::atomic_store(&followSnapshot,std::make_shared<const Frame>(std::move(f)));};
 if(request.epoch!=camera.epoch){finish();return;}
 auto before=gnomeBridge.current;auto previousStatus=gnomeBridge.status;bool full=false;
 if(gnomeBridge.needsScan(f,camera.tick)&&camera.tick>=nextGnomeScan){nextGnomeScan=nextCapture=camera.tick+200;capture(camera);auto inventory=std::atomic_load(&snapshot);if(inventory->epoch==camera.epoch&&inventory->tick==camera.tick){gnomeBridge.step(*inventory,camera.tick,true);full=true;if(gnomeBridge.current!=before)f=*inventory;}}
 if(!full)gnomeBridge.step(f,camera.tick,false);
 f.requestedFollowHandle=request.handle;f.followedHandle=gnomeBridge.current;f.followRoute=gnomeBridge.status;
 if(previousStatus!=gnomeBridge.status||before!=gnomeBridge.current)log("Gnome route: "+gnomeBridge.status+" source="+std::to_string(request.handle)+" target="+std::to_string(gnomeBridge.current));
 f.status=f.records.empty()?"Follow target unavailable":"Target-only network pose update";finish();
}
inline void onFrame(const GameCameraFrame& camera,bool followDemand=true)noexcept{
 try{auto request=std::atomic_load(&followRequest);const bool following=followDemand&&request->enabled;
 static bool wasFollowing=false;
 if(!following&&wasFollowing){nextFollow=0;std::atomic_store(&followSnapshot,std::make_shared<const Frame>());}
 wasFollowing=following;
 bool active=enabled.load()||browseRequested.load()||autoRequested.load()||cinematicRequested.load()||following;if(!active){if(wasEnabled){cinematicExcluded={};classes.clear();models.clear();bound=faulted=modelReady=false;bindingChecks.clear();list=modelInfo=nullptr;std::atomic_store(&followSnapshot,std::make_shared<const Frame>());Frame f;f.epoch=camera.epoch;f.tick=camera.tick;publish(std::move(f));}wasEnabled=false;return;}
 const bool reset=resetRequested.exchange(false)||epoch!=camera.epoch;
 if(reset||!wasEnabled){cinematicExcluded={};classes.clear();models.clear();bound=faulted=modelReady=false;bindingChecks.clear();nextCapture=nextFollow=nextGnomeScan=nextAutomatic=0;if(reset)gnomeBridge={};epoch=camera.epoch;wasEnabled=true;}
 auto automatic=std::atomic_load(&automaticRequest);if(automatic->enabled&&camera.tick>=nextAutomatic){nextAutomatic=camera.tick+33;auto frame=captureSelected(camera,*automatic,automatic->handle);std::atomic_store(&automaticSnapshot,std::make_shared<const Frame>(std::move(frame)));}
 if(following&&camera.tick>=nextFollow){nextFollow=camera.tick+33;captureFollow(camera,*request);}
 if((enabled.load()||browseRequested.load()||autoRequested.load())&&camera.tick>=nextCapture){nextCapture=camera.tick+200;capture(camera);}
 }catch(...){faulted=true;log("Capture stopped after an exception; toggle diagnostics to retry");}
}
#if DANGO_DIAGNOSTICS
inline nlohmann::json jsonFrame(const Frame& f){
 nlohmann::json out={{"schema",1},{"diagnostic_build",10},{"epoch",f.epoch},{"tick",f.tick},{"status",f.status},{"pose_space","network_raw"},{"occupied",f.occupied},{"unknown_class",f.unknownClass},{"unknown_base",f.unknownBase},{"unknown_tables",f.unknownTables},{"getter_hints",f.getterHints},{"binding_checks",f.bindingChecks},{"model_lookup_available",f.modelLookup},{"objects",nlohmann::json::array()}};
 out["requested_follow_handle"]=f.requestedFollowHandle;out["followed_handle"]=f.followedHandle;out["follow_route"]=f.followRoute;
 for(auto& r:f.records){nlohmann::json item={{"handle",r.handle},{"index",r.index},{"serial",r.serial},{"class",r.className},{"class_id",r.classId},{"model",r.modelName}};
 auto vector=[&](const char* key,const std::optional<Vec3>& v){if(v)item[key]={v->x,v->y,v->z};};vector("origin",r.networkOrigin);vector("angles",r.networkAngles);
 if(r.worldModelIndex)item["world_model_index"]=*r.worldModelIndex;if(r.isCarryable)item["is_carryable"]=*r.isCarryable;if(r.effects)item["effects"]=*r.effects;
 if(r.zombieClass)item["zombie_class"]=*r.zombieClass;
 if(r.character)item["survivor_character"]=*r.character;if(r.health)item["health"]=*r.health;if(r.lifeState)item["life_state"]=*r.lifeState;if(r.parent)item["parent_handle"]=*r.parent;if(r.parentAttachment)item["parent_attachment"]=*r.parentAttachment;if(r.dormant)item["dormant_candidate"]=*r.dormant;if(r.team)item["team"]=*r.team;if(r.modelIndex)item["model_index"]=*r.modelIndex;if(r.owner)item["owner_handle"]=*r.owner;if(r.weaponOwner)item["weapon_owner_handle"]=*r.weaponOwner;if(r.activeWeapon)item["active_weapon_handle"]=*r.activeWeapon;if(r.viewModel)item["viewmodel_handle"]=*r.viewModel;out["objects"].push_back(std::move(item));}return out;
}
// Only called from the existing background worker; never writes on game/render threads.
inline void drain(const std::filesystem::path& directory){
 static uint64_t next=0,last=0;uint64_t tick=GetTickCount64();bool requested=dumpRequested.exchange(false);if(!requested&&(!enabled||tick<next))return;next=tick+1000;auto frame=std::atomic_load(&snapshot);if(!frame->tick||(!requested&&frame->tick==last))return;
 try{std::filesystem::create_directories(directory);auto output=jsonFrame(*frame);auto request=std::atomic_load(&followRequest);if(request->enabled){auto target=std::atomic_load(&followSnapshot);output["follow"]={{"request_epoch",request->epoch},{"request_handle",request->handle},{"snapshot",jsonFrame(*target)}};}auto automatic=std::atomic_load(&automaticRequest);if(autoRequested.load()||automatic->enabled)output["automatic_follow"]={{"request_epoch",automatic->epoch},{"request_handle",automatic->handle},{"enabled",automatic->enabled},{"snapshot",jsonFrame(*std::atomic_load(&automaticSnapshot))}};std::ofstream file(directory/L"entities.jsonl",std::ios::app|std::ios::binary);file<<output.dump(-1,' ',false,nlohmann::json::error_handler_t::replace)<<'\n';file.flush();if(!file)throw std::runtime_error("write failed");last=frame->tick;++fileFrames;}
 catch(const std::exception& e){enabled=false;log(std::string("Diagnostic output failed: ")+e.what());}
}
#else
inline void drain(const std::filesystem::path&){}
#endif
}
