#pragma once
#include "client.hpp"
namespace l4npresent {
constexpr unsigned Capacity=32;
inline std::atomic<std::uint32_t> state{Idle};
inline thread_local unsigned dispatchDepth=0,presentDepth=0,resetDepth=0;
struct Depth {unsigned& v;explicit Depth(unsigned& d):v(d){++v;}~Depth(){--v;}Depth(const Depth&)=delete;};
template<class T> struct Ref {
 T* p=nullptr;~Ref(){if(p)p->Release();}
 Ref()=default;Ref(const Ref&)=delete;Ref& operator=(const Ref&)=delete;
};
struct Slot {std::uint32_t token=0;Client c{};bool registered=false,initialized=false;std::atomic<bool> enabled{false};};
struct Lease {
 Slot* slot=nullptr;bool admitted=false,prepared=false;std::uint32_t outcome=NoDraw;
 void begin(Slot& s,bool requireInitialized=true) noexcept {
  if(!s.enabled.load(std::memory_order_acquire)||(requireInitialized&&!s.initialized))return;
  try{if(s.c.enter(s.c.user)){slot=&s;admitted=true;}}catch(...){}
 }
 ~Lease(){if(admitted){if(prepared)try{slot->c.finish(slot->c.user,outcome);}catch(...){}try{slot->c.leave(slot->c.user);}catch(...){}}}
 Lease()=default;Lease(const Lease&)=delete;Lease& operator=(const Lease&)=delete;
};
struct Backup {
 IDirect3DSurface9* clean=nullptr;IDirect3DDevice9* owner=nullptr;D3DSURFACE_DESC desc{};std::uint64_t generation=0,lastUsed=0;
 void release() noexcept {if(clean)clean->Release();clean=nullptr;owner=nullptr;}
 bool prepare(IDirect3DDevice9* d,const D3DSURFACE_DESC& x,std::uint64_t gen) noexcept {
  if(clean&&(owner!=d||generation!=gen||desc.Width!=x.Width||desc.Height!=x.Height||desc.Format!=x.Format||desc.MultiSampleType!=x.MultiSampleType||desc.MultiSampleQuality!=x.MultiSampleQuality))release();
  if(!clean){if(FAILED(d->CreateRenderTarget(x.Width,x.Height,x.Format,x.MultiSampleType,x.MultiSampleQuality,FALSE,&clean,nullptr))||!clean){release();return false;}owner=d;desc=x;generation=gen;}
  lastUsed=GetTickCount64();return true;
 }
 void idle() noexcept {if(clean&&GetTickCount64()-lastUsed>=5000)release();}
};
struct Patch {void** slot=nullptr;void* before=nullptr;void* after=nullptr;};
struct Runtime {
 std::recursive_mutex transaction;
 std::mutex patchWriter; // never held over COM calls or client dispatch
 std::array<Slot,Capacity> slots{};std::uint32_t nextToken=1;unsigned limit=0;
 int find(std::uint32_t t)const {for(unsigned i=0;i<limit;++i)if(slots[i].registered&&slots[i].token==t)return int(i);return -1;}
 std::array<Patch,128> patches{};std::atomic<unsigned> patchCount{0};
 std::atomic<IDirect3DDevice9*> device{nullptr};std::atomic<IDirect3DDevice9Ex*> ex{nullptr};
 std::atomic<bool> additionalChainHookFailed{false};
 std::uint64_t generation=0;unsigned notifiedMask=0;bool usable=false;
 Backup backup;
 bool matches(IDirect3DDevice9* d)const noexcept{return d&&(d==device.load(std::memory_order_acquire)||static_cast<void*>(d)==static_cast<void*>(ex.load(std::memory_order_acquire)));}
 bool any()const noexcept{return limit!=0;}
};
inline Runtime& runtime(){static Runtime* r=new Runtime;return *r;}
inline void fail(Runtime& r) noexcept {r.usable=false;r.backup.release();state.store(Failed,std::memory_order_release);}
inline void* original(void* object,unsigned index) noexcept {
 auto& r=runtime();auto table=*reinterpret_cast<void***>(object);auto n=r.patchCount.load(std::memory_order_acquire);
 for(unsigned i=0;i<n;++i)if(r.patches[i].slot==table+index)return r.patches[i].before;
 return nullptr;
}
// A separate short writer lock avoids blocking swap-chain discovery on a
// native Present running under the transaction lock. No COM calls under it.
// Published records never change after successful CAS.
inline bool patch(Runtime& r,void* object,unsigned index,void* after) {
 if(!object)return false;std::lock_guard<std::mutex> lock(r.patchWriter);auto slot=*reinterpret_cast<void***>(object)+index;
 auto n=r.patchCount.load(std::memory_order_acquire);
 for(unsigned i=0;i<n;++i)if(r.patches[i].slot==slot)return r.patches[i].after==after;
 if(n>=r.patches.size()||!*slot||*slot==after)return false;
 DWORD old=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))return false;
 auto before=*slot;r.patches[n]={slot,before,after};r.patchCount.store(n+1,std::memory_order_release);
 auto actual=InterlockedCompareExchangePointer(slot,after,before);
 DWORD ignored=0;VirtualProtect(slot,sizeof(void*),old,&ignored);
 if(actual!=before){r.patchCount.store(n,std::memory_order_release);return false;}return true;
}
inline HRESULT WINAPI devicePresent(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*);
inline HRESULT WINAPI chainPresent(IDirect3DSwapChain9*,const RECT*,const RECT*,HWND,const RGNDATA*,DWORD);
inline HRESULT WINAPI presentEx(IDirect3DDevice9Ex*,const RECT*,const RECT*,HWND,const RGNDATA*,DWORD);
inline HRESULT WINAPI reset(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*);
inline HRESULT WINAPI resetEx(IDirect3DDevice9Ex*,D3DPRESENT_PARAMETERS*,D3DDISPLAYMODEEX*);
inline HRESULT WINAPI getChain(IDirect3DDevice9*,UINT,IDirect3DSwapChain9**);
inline HRESULT WINAPI addChain(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*,IDirect3DSwapChain9**);
inline bool attachChain(Runtime& r,IDirect3DSwapChain9* c){return patch(r,c,3,reinterpret_cast<void*>(&chainPresent));}
inline bool install(Runtime& r,IDirect3DDevice9* d) {
 Ref<IDirect3DSwapChain9> chain;
 if(FAILED(d->GetSwapChain(0,&chain.p))||!chain.p)return false;
 Ref<IDirect3DDevice9Ex> ex;
 if(SUCCEEDED(d->QueryInterface(__uuidof(IDirect3DDevice9Ex),reinterpret_cast<void**>(&ex.p))))r.ex=ex.p;else r.ex=nullptr;
 return patch(r,d,17,reinterpret_cast<void*>(&devicePresent))&&patch(r,d,16,reinterpret_cast<void*>(&reset))&&
  patch(r,d,14,reinterpret_cast<void*>(&getChain))&&patch(r,d,13,reinterpret_cast<void*>(&addChain))&&attachChain(r,chain.p)&&
  (!ex.p||(patch(r,ex.p,121,reinterpret_cast<void*>(&presentEx))&&patch(r,ex.p,132,reinterpret_cast<void*>(&resetEx))));
}
template<class Native> HRESULT present(IDirect3DDevice9* d,IDirect3DSwapChain9* chain,std::uint32_t path,Native&& native) noexcept {
 bool called=false;HRESULT result=E_FAIL;
 auto invoke=[&]() noexcept {if(!called){called=true;try{result=native();}catch(...){result=E_FAIL;}}return result;};
 if(presentDepth||resetDepth||state.load(std::memory_order_acquire)!=Ready)return invoke();
 Depth nesting(presentDepth);
 try{
  auto& r=runtime();std::lock_guard<std::recursive_mutex> lock(r.transaction);
  if(state.load()!=Ready||!r.matches(d)||!r.usable)return invoke();
  if(!r.any()){r.backup.release();return invoke();}
  Depth active(dispatchDepth);
  Frame frame{sizeof(Frame),Version,path,d,chain,r.generation};
  std::array<Lease,Capacity> leases;std::array<bool,Capacity> wanted{};
  bool any=false;
  for(unsigned i=0;i<r.limit;++i){auto& l=leases[i];l.begin(r.slots[i]);if(!l.admitted)continue;l.prepared=true;
   try{wanted[i]=l.slot->c.prepare(l.slot->c.user,&frame)==S_OK;}catch(...){wanted[i]=false;}
   if(wanted[i])l.outcome=Skipped;any=any||wanted[i];
  }
  if(!any){r.backup.idle();return invoke();}
  if(FAILED(d->TestCooperativeLevel())){r.backup.release();return invoke();}
  Ref<IDirect3DSurface9> back;
  HRESULT acquired=chain?chain->GetBackBuffer(0,D3DBACKBUFFER_TYPE_MONO,&back.p):d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back.p);
  D3DSURFACE_DESC desc{};
  if(FAILED(acquired)||!back.p||FAILED(back.p->GetDesc(&desc))||!r.backup.prepare(d,desc,frame.generation))return invoke();
  Ref<IDirect3DSurface9> clean;clean.p=r.backup.clean;clean.p->AddRef();
  if(FAILED(d->StretchRect(back.p,nullptr,clean.p,nullptr,D3DTEXF_NONE)))return invoke();
  Draw draw{frame,back.p,desc};bool drawOk=true,restorationUncertain=false;
  for(unsigned i=0;i<r.limit&&drawOk;++i)if(wanted[i]){
   auto& l=leases[i];HRESULT hr=E_UNEXPECTED;
   try{hr=l.slot->c.draw(l.slot->c.user,&draw);}catch(...){}
   l.outcome=hr==S_OK?Drawn:hr==S_FALSE?Skipped:DrawFailed;
   drawOk=SUCCEEDED(hr);restorationUncertain=hr==E_UNEXPECTED;
   if(r.generation!=frame.generation||!r.usable)drawOk=false;
  }
  // A failed renderer must not contaminate the next renderer. Restore the
  // pristine color before presenting if possible; never call Present twice.
  const bool valid=r.generation==frame.generation&&r.usable;
  if(!drawOk&&valid){
   for(auto& l:leases)if(l.outcome==Drawn)l.outcome=DrawFailed;
   if(FAILED(d->StretchRect(clean.p,nullptr,back.p,nullptr,D3DTEXF_NONE)))restorationUncertain=true;
  }
  if(restorationUncertain){r.usable=false;for(auto& l:leases)if(l.outcome!=NoDraw)l.outcome=RestoreFailed;}
  invoke();
  if(drawOk&&r.generation==frame.generation&&r.usable){
   // A failed nonblocking Present may leave the same live backbuffer in use.
   // Restore it too, provided the device is not lost.
   if(SUCCEEDED(result)||SUCCEEDED(d->TestCooperativeLevel())){
    if(FAILED(d->StretchRect(clean.p,nullptr,back.p,nullptr,D3DTEXF_NONE))){r.usable=false;for(auto& l:leases)if(l.outcome!=NoDraw)l.outcome=RestoreFailed;}
   }else r.usable=false;
  }
  return result;
 }catch(...){return invoke();}
}
inline HRESULT WINAPI devicePresent(IDirect3DDevice9* d,const RECT* s,const RECT* t,HWND w,const RGNDATA* dirty){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*)>(original(d,17));
 if(!f)return E_FAIL;return present(d,nullptr,DevicePresent,[&]{return f(d,s,t,w,dirty);});
}
inline HRESULT WINAPI chainPresent(IDirect3DSwapChain9* c,const RECT* s,const RECT* t,HWND w,const RGNDATA* dirty,DWORD flags){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DSwapChain9*,const RECT*,const RECT*,HWND,const RGNDATA*,DWORD)>(original(c,3));
 if(!f)return E_FAIL;if(presentDepth||resetDepth||state.load()!=Ready)return f(c,s,t,w,dirty,flags);
 Ref<IDirect3DDevice9> d;if(FAILED(c->GetDevice(&d.p))||!d.p)return f(c,s,t,w,dirty,flags);
 return present(d.p,c,ChainPresent,[&]{return f(c,s,t,w,dirty,flags);});
}
inline HRESULT WINAPI presentEx(IDirect3DDevice9Ex* d,const RECT* s,const RECT* t,HWND w,const RGNDATA* dirty,DWORD flags){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9Ex*,const RECT*,const RECT*,HWND,const RGNDATA*,DWORD)>(original(d,121));
 if(!f)return E_FAIL;return present(d,nullptr,DevicePresentEx,[&]{return f(d,s,t,w,dirty,flags);});
}
inline void observeChain(IDirect3DDevice9* d,IDirect3DSwapChain9* c) noexcept{
 if(!c||state.load()!=Ready)return;
 try{auto& r=runtime();if(r.matches(d)&&!attachChain(r,c))r.additionalChainHookFailed=true;}catch(...){runtime().additionalChainHookFailed=true;}
 // Optional additional chain failure does not disable the active primary
 // device or strand its default-pool resources before a future Reset.
}
inline HRESULT WINAPI getChain(IDirect3DDevice9* d,UINT i,IDirect3DSwapChain9** c){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,UINT,IDirect3DSwapChain9**)>(original(d,14));if(!f)return E_FAIL;
 auto hr=f(d,i,c);if(SUCCEEDED(hr)&&c&&*c)observeChain(d,*c);return hr;
}
inline HRESULT WINAPI addChain(IDirect3DDevice9* d,D3DPRESENT_PARAMETERS* p,IDirect3DSwapChain9** c){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*,IDirect3DSwapChain9**)>(original(d,13));if(!f)return E_FAIL;
 auto hr=f(d,p,c);if(SUCCEEDED(hr)&&c&&*c)observeChain(d,*c);return hr;
}
template<class Native> HRESULT resetTransaction(IDirect3DDevice9* d,D3DPRESENT_PARAMETERS* p,BOOL ex,Native&& native) noexcept{
 bool called=false;HRESULT result=E_FAIL;auto invoke=[&]()noexcept{if(!called){called=true;try{result=native();}catch(...){result=E_FAIL;}}return result;};
 if(resetDepth||state.load()!=Ready)return invoke();
 Depth nesting(resetDepth);
 try{
  auto& r=runtime();std::lock_guard<std::recursive_mutex> lock(r.transaction);
  if(!r.matches(d)||state.load()!=Ready)return invoke();
  r.usable=false;++r.generation;r.backup.release();
  // Unexpected Reset reentered from a draw/Present must not invalidate live
  // adapter data. Forward it, leave overlays suspended until a clean Reset.
  if(presentDepth)return invoke();
  Depth active(dispatchDepth);std::array<Lease,Capacity> leases;std::array<bool,Capacity> ok{};
  for(unsigned i=0;i<r.limit;++i){auto& l=leases[i];l.begin(r.slots[i],false);if(!l.admitted)continue;
   try{ok[i]=SUCCEEDED(l.slot->c.beforeReset(l.slot->c.user,d,p,ex));}catch(...){ok[i]=false;}
  }
  invoke();
  if(SUCCEEDED(result)){
   Ref<IDirect3DSwapChain9> c;if(FAILED(d->GetSwapChain(0,&c.p))||!c.p||!attachChain(r,c.p))fail(r);
   r.usable=state.load()==Ready;
  }
  for(unsigned i=0;i<r.limit;++i){auto& l=leases[i];if(!l.admitted)continue;
   try{const auto hr=l.slot->c.afterReset(l.slot->c.user,d,result,ex);l.slot->initialized=ok[i]&&SUCCEEDED(hr)&&SUCCEEDED(result);}catch(...){l.slot->initialized=false;}
  }
  return result;
 }catch(...){return invoke();}
}
inline HRESULT WINAPI reset(IDirect3DDevice9* d,D3DPRESENT_PARAMETERS* p){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*)>(original(d,16));if(!f)return E_FAIL;
 return resetTransaction(d,p,FALSE,[&]{return f(d,p);});
}
inline HRESULT WINAPI resetEx(IDirect3DDevice9Ex* d,D3DPRESENT_PARAMETERS* p,D3DDISPLAYMODEEX* m){
 auto f=reinterpret_cast<HRESULT(WINAPI*)(IDirect3DDevice9Ex*,D3DPRESENT_PARAMETERS*,D3DDISPLAYMODEEX*)>(original(d,132));if(!f)return E_FAIL;
 return resetTransaction(d,p,TRUE,[&]{return f(d,p,m);});
}
inline std::uint32_t WINAPI status(){return state.load(std::memory_order_acquire);}
inline HRESULT WINAPI add(const Client* c,std::uint32_t* token){
 if(!c||!token||c->size!=sizeof(Client)||c->version!=Version||c->id<1||!c->enter||!c->leave||!c->prepare||!c->draw||!c->finish||!c->created||!c->beforeReset||!c->afterReset)return E_INVALIDARG;
 try{auto& r=runtime();std::lock_guard<std::recursive_mutex> lock(r.transaction);if(state.load()!=Ready||dispatchDepth)return E_FAIL;
  unsigned index=Capacity;
  for(unsigned i=0;i<Capacity;++i){
   if(r.slots[i].registered){if(r.slots[i].c.id==c->id)return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);}
   else if(index==Capacity)index=i;
  }
  if(index==Capacity||!r.nextToken)return E_OUTOFMEMORY;
  auto& s=r.slots[index];s.token=r.nextToken++;s.initialized=false;
  if(index>=r.limit)r.limit=index+1;
  s.c=*c;s.registered=true;s.enabled.store(true,std::memory_order_release);*token=s.token;return S_OK;
 }catch(...){return E_FAIL;}
}
inline HRESULT WINAPI notifyDevice(std::uint32_t token,IDirect3DDevice9* d){
 if(!token||!d)return E_INVALIDARG;
 try{auto& r=runtime();std::lock_guard<std::recursive_mutex> lock(r.transaction);
  const int index=r.find(token);if(index<0)return E_INVALIDARG;
  if(state.load()!=Ready||dispatchDepth||!r.slots[index].enabled.load())return E_FAIL;
  const unsigned bit=1u<<index;
  // Each L4N client reports the same creation event once. A repeated
  // notification from that client denotes a new generation even if the
  // allocator reused the device address. The other client joins that generation.
  if(!r.matches(d)||(r.notifiedMask&bit)){
   r.usable=false;r.backup.release();++r.generation;r.device=d;r.ex=nullptr;r.notifiedMask=0;
   for(auto& s:r.slots)s.initialized=false;
   if(!install(r,d)||state.load()!=Ready){
    // The adapter's create notification also drops all old device resources.
    // Keep the native chain callable even if installation could not complete.
    Depth cleanup(dispatchDepth);for(auto& s:r.slots){Lease l;l.begin(s,false);if(l.admitted)try{s.c.created(s.c.user,d);}catch(...){}}
    fail(r);return E_FAIL;
   }r.usable=true;
  }
  r.notifiedMask|=bit;
  Depth active(dispatchDepth);
  for(auto& s:r.slots)if(!s.initialized){Lease l;l.begin(s,false);if(!l.admitted)continue;
   try{s.initialized=SUCCEEDED(s.c.created(s.c.user,r.device.load()));}catch(...){s.initialized=false;}
  }
  return r.usable&&r.slots[index].initialized?S_OK:E_FAIL;
 }catch(...){return E_FAIL;}
}
inline HRESULT WINAPI remove(std::uint32_t token){
 if(!token)return E_INVALIDARG;
 try{auto& r=runtime();
  if(dispatchDepth)return E_PENDING;
  std::unique_lock<std::recursive_mutex> lock(r.transaction,std::try_to_lock);
  if(!lock.owns_lock())return E_PENDING;
  const int index=r.find(token);if(index<0)return E_INVALIDARG;
  auto& s=r.slots[index];s.enabled=false;s.initialized=false;s.registered=false;s.c={};s.token=0;
  r.notifiedMask&=~(1u<<index);
  while(r.limit&&!r.slots[r.limit-1].registered)--r.limit;
  if(!r.any())r.backup.release();
  // Process-pinned forwarding remains valid after the installing client leaves.
  return S_OK;
 }catch(...){return E_FAIL;}
}
inline Api api(){return {sizeof(Api),Version,&status,&add,&notifyDevice,&remove};}
inline BOOL getApi(std::uint32_t version,Api* out,std::uint32_t bytes) noexcept {
 if(version!=Version||!out||bytes!=sizeof(Api))return FALSE;*out=api();return TRUE;
}
struct Endpoint {
 Api remote{};std::uint32_t token=0;bool host=false,attempted=false;
 HRESULT connect(const Client& client,IDirect3DDevice9* d) noexcept {
  if(!d)return E_INVALIDARG;
  if(dispatchDepth)return E_PENDING;
  try{
   ElectionLock election;if(!election.owned)return E_PENDING;
   if(token)return remote.device(token,d);
   if(attempted)return E_FAIL;
   bool found=false;Api selected{};if(!discover(selected,found))return E_FAIL;
   // Discovery has not installed any callbacks and can be retried on a later device notice.
   attempted=true;
   if(!found){
    HMODULE pinned=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&getApi),&pinned))return E_FAIL;
    state.store(Starting,std::memory_order_release);
    try{auto& r=runtime();std::lock_guard<std::recursive_mutex> lock(r.transaction);r.device=d;r.generation=1;
     if(!install(r,d)){fail(r);return E_FAIL;}r.usable=true;state.store(Ready,std::memory_order_release);
    }catch(...){state.store(Failed);return E_FAIL;}
    selected=api();host=true;
   }
   remote=selected;auto hr=remote.add(&client,&token);if(FAILED(hr))return hr;
   return remote.device(token,d);
  }catch(...){return E_FAIL;}
 }
 HRESULT disconnect() noexcept {
  if(!token)return S_OK;
  const auto hr=remote.remove(token);if(SUCCEEDED(hr)){token=0;attempted=false;host=false;};return hr;
 }
};
}
extern "C" __declspec(dllexport) BOOL WINAPI L4NPresentBrokerGetApi(std::uint32_t version,l4npresent::Api* out,std::uint32_t bytes){
 return l4npresent::getApi(version,out,bytes);
}
