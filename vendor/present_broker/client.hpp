#pragma once
// Shared Present Broker V2. Identical vendored source in both plugins.
// Process-lifetime broker and thunks; no background work or per-frame discovery.
#include <windows.h>
#include <tlhelp32.h>
#include <d3d9.h>
#include <atomic>
#include <array>
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <cstdio>
#include <cwchar>
#include <new>
namespace l4npresent {
constexpr std::uint32_t Version=2;
enum : std::uint32_t { Idle=0, Ready=1, Failed=2, Starting=3 };
enum : std::uint32_t { Visual=1, Dango=2 };
enum : std::uint32_t { DevicePresent=0, ChainPresent=1, DevicePresentEx=2 };
enum : std::uint32_t { NoDraw=0, Skipped=1, Drawn=2, DrawFailed=3, RestoreFailed=4 };
#pragma pack(push,4)
struct Frame {
 std::uint32_t size,version,path;
 IDirect3DDevice9* device;
 IDirect3DSwapChain9* chain;
 std::uint64_t generation;
};
struct Draw { Frame frame; IDirect3DSurface9* back; D3DSURFACE_DESC desc; };
struct Client {
 std::uint32_t size,version,id;
 void* user;
 BOOL (WINAPI* enter)(void*);
 void (WINAPI* leave)(void*);
 HRESULT (WINAPI* prepare)(void*,const Frame*);
 HRESULT (WINAPI* draw)(void*,const Draw*);
 void (WINAPI* finish)(void*,std::uint32_t);
 HRESULT (WINAPI* created)(void*,IDirect3DDevice9*);
 HRESULT (WINAPI* beforeReset)(void*,IDirect3DDevice9*,const D3DPRESENT_PARAMETERS*,BOOL);
 HRESULT (WINAPI* afterReset)(void*,IDirect3DDevice9*,HRESULT,BOOL);
};
struct Api {
 std::uint32_t size,version;
 std::uint32_t (WINAPI* status)();
 HRESULT (WINAPI* add)(const Client*,std::uint32_t*);
 HRESULT (WINAPI* device)(std::uint32_t,IDirect3DDevice9*);
 HRESULT (WINAPI* remove)(std::uint32_t);
};
#pragma pack(pop)
static_assert(sizeof(void*)==4,"Broker V2 x86 only");
static_assert(sizeof(Frame)==28 && offsetof(Frame,generation)==20 && sizeof(Draw)==64,"Frame ABI mismatch");
static_assert(sizeof(Client)==48 && offsetof(Client,enter)==16,"Client ABI mismatch");
static_assert(sizeof(Api)==24 && offsetof(Api,status)==8,"Api ABI mismatch");
using GetApi=BOOL (WINAPI*)(std::uint32_t,Api*,std::uint32_t);
struct ElectionLock {
 HANDLE handle=nullptr;bool owned=false;
 ElectionLock(){wchar_t name[96]{};std::swprintf(name,96,L"Local\\L4NPresentBroker.%lu",static_cast<unsigned long>(GetCurrentProcessId()));handle=CreateMutexW(nullptr,FALSE,name);if(handle){auto wait=WaitForSingleObject(handle,1500);owned=wait==WAIT_OBJECT_0;if(wait==WAIT_ABANDONED)ReleaseMutex(handle);}}
 ~ElectionLock(){if(owned)ReleaseMutex(handle);if(handle)CloseHandle(handle);}
};
inline bool discover(Api& host,bool& found) noexcept {
 found=false;HANDLE snapshot=INVALID_HANDLE_VALUE;
 for(unsigned i=0;i<3;++i){snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,GetCurrentProcessId());if(snapshot!=INVALID_HANDLE_VALUE||GetLastError()!=ERROR_BAD_LENGTH)break;}
 if(snapshot==INVALID_HANDLE_VALUE)return false;
 bool good=true;MODULEENTRY32W entry{};entry.dwSize=sizeof(entry);
 if(!Module32FirstW(snapshot,&entry)){CloseHandle(snapshot);return false;}
 do{
  HMODULE module=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(entry.modBaseAddr),&module))continue;
  auto query=reinterpret_cast<GetApi>(GetProcAddress(module,"L4NPresentBrokerGetApi"));
  if(query){Api other{};
   if(!query(Version,&other,sizeof(other))||other.size!=sizeof(Api)||other.version!=Version||!other.status||!other.add||!other.device||!other.remove)good=false;
   else {auto s=other.status();if(s==Ready){if(found)good=false;else{HMODULE pinned=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(query),&pinned))good=false;else{host=other;found=true;}}}else if(s!=Idle)good=false;}
  }
  FreeLibrary(module);if(!good)break;
 }while(Module32NextW(snapshot,&entry));
 if(good&&GetLastError()!=ERROR_NO_MORE_FILES)good=false;
 CloseHandle(snapshot);return good;
}
// Client-only entry point. No host export or hook installation.
struct Subscriber {
 Api remote{};std::uint32_t token=0;
 HRESULT connect(const Client& client,IDirect3DDevice9* device) noexcept {
  if(!device)return E_INVALIDARG;
  if(token)return remote.device(token,device);
  ElectionLock election;if(!election.owned)return E_PENDING;
  bool found=false;if(!discover(remote,found))return E_FAIL;
  if(!found)return E_PENDING;
  auto hr=remote.add(&client,&token);
  return FAILED(hr)?hr:remote.device(token,device);
 }
 HRESULT disconnect() noexcept {
  if(!token)return S_OK;
  auto hr=remote.remove(token);if(SUCCEEDED(hr))token=0;return hr;
 }
};
}
