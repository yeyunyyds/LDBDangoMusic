// No game or graphics adapter required: real x86 DLL election and vtable
// interception against a minimal fake D3D9 device, chain and two surfaces.
#include <windows.h>
#include <d3d9.h>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
struct FixtureSurface {void** table;int value;LONG references;};
struct Counters {unsigned created,beforeReset,afterReset,prepared,drawn,finished,outcome;};
struct Object {void** table;};
static std::array<void*,119> deviceTable{};
static std::array<void*,10> chainTable{};
static std::array<void*,17> surfaceTable{};
static Object dev{deviceTable.data()},chain{chainTable.data()};
static FixtureSurface back{surfaceTable.data(),100,1},clean{surfaceTable.data(),0,0};
static unsigned copies=0,devicePresents=0,chainPresents=0,resets=0,allocations=0;
static int shown=0;static bool failCopy=false,failRestore=false,failReset=false,nested=false;
static IDirect3DDevice9* device(){return reinterpret_cast<IDirect3DDevice9*>(&dev);}
static IDirect3DSwapChain9* swap(){return reinterpret_cast<IDirect3DSwapChain9*>(&chain);}
static IDirect3DSurface9* surface(FixtureSurface& s){return reinterpret_cast<IDirect3DSurface9*>(&s);}
static HRESULT WINAPI query(void*,REFIID,void** out){*out=nullptr;return E_NOINTERFACE;}
static ULONG WINAPI objectRef(void*){return 1;}
static ULONG WINAPI surfaceAdd(FixtureSurface* s){return ++s->references;}
static ULONG WINAPI surfaceRelease(FixtureSurface* s){assert(s->references>0);return --s->references;}
static HRESULT WINAPI cooperative(void*){return S_OK;}
static HRESULT WINAPI getChain(void*,UINT,IDirect3DSwapChain9** out){*out=swap();return S_OK;}
static HRESULT WINAPI addChain(void*,D3DPRESENT_PARAMETERS*,IDirect3DSwapChain9** out){*out=swap();return S_OK;}
static HRESULT WINAPI chainDevice(void*,IDirect3DDevice9** out){*out=device();return S_OK;}
static HRESULT WINAPI deviceBack(void*,UINT,UINT,D3DBACKBUFFER_TYPE,IDirect3DSurface9** out){*out=surface(back);++back.references;return S_OK;}
static HRESULT WINAPI chainBack(void*,UINT,D3DBACKBUFFER_TYPE,IDirect3DSurface9** out){*out=surface(back);++back.references;return S_OK;}
static HRESULT WINAPI desc(void*,D3DSURFACE_DESC* out){*out={};out->Width=640;out->Height=480;out->Format=D3DFMT_X8R8G8B8;return S_OK;}
static HRESULT WINAPI target(void*,UINT,UINT,D3DFORMAT,D3DMULTISAMPLE_TYPE,DWORD,BOOL,IDirect3DSurface9** out,HANDLE*){
 assert(clean.references==0);++allocations;clean.references=1;*out=surface(clean);return S_OK;
}
static HRESULT WINAPI stretch(void*,IDirect3DSurface9* src,const RECT*,IDirect3DSurface9* dst,const RECT*,D3DTEXTUREFILTERTYPE){
 ++copies;if(failCopy){failCopy=false;return E_FAIL;}if(failRestore&&src==surface(clean))return E_FAIL;
 reinterpret_cast<FixtureSurface*>(dst)->value=reinterpret_cast<FixtureSurface*>(src)->value;return S_OK;
}
static HRESULT WINAPI chainPresent(void*,const RECT*,const RECT*,HWND,const RGNDATA*,DWORD){++chainPresents;shown=back.value;return S_OK;}
static HRESULT WINAPI devicePresent(void*,const RECT*,const RECT*,HWND,const RGNDATA*){++devicePresents;if(nested)return swap()->Present(nullptr,nullptr,nullptr,nullptr,0);shown=back.value;return S_OK;}
static HRESULT WINAPI reset(void*,D3DPRESENT_PARAMETERS*){++resets;assert(clean.references==0);return failReset?D3DERR_DEVICELOST:S_OK;}
template<class F> static void set(void** table,unsigned n,F f){table[n]=reinterpret_cast<void*>(f);}
static void init(){
 set(deviceTable.data(),0,&query);set(deviceTable.data(),1,&objectRef);set(deviceTable.data(),2,&objectRef);set(deviceTable.data(),3,&cooperative);
 set(deviceTable.data(),13,&addChain);set(deviceTable.data(),14,&getChain);set(deviceTable.data(),16,&reset);set(deviceTable.data(),17,&devicePresent);
 set(deviceTable.data(),18,&deviceBack);set(deviceTable.data(),28,&target);set(deviceTable.data(),34,&stretch);
 set(chainTable.data(),1,&objectRef);set(chainTable.data(),2,&objectRef);set(chainTable.data(),3,&chainPresent);set(chainTable.data(),5,&chainBack);set(chainTable.data(),8,&chainDevice);
 set(surfaceTable.data(),1,&surfaceAdd);set(surfaceTable.data(),2,&surfaceRelease);set(surfaceTable.data(),12,&desc);
}
struct Client {
 HMODULE module;
 HRESULT (*connect)(IDirect3DDevice9*);
 void (*set)(BOOL,BOOL);
 void (*counts)(Counters*);
 HRESULT (*disconnect)();
 BOOL (*host)();
 explicit Client(const wchar_t* path):module(LoadLibraryW(path)){
  assert(module);
  connect=reinterpret_cast<decltype(connect)>(GetProcAddress(module,"FixtureConnect"));
  set=reinterpret_cast<decltype(set)>(GetProcAddress(module,"FixtureSet"));
  counts=reinterpret_cast<decltype(counts)>(GetProcAddress(module,"FixtureCounts"));
  disconnect=reinterpret_cast<decltype(disconnect)>(GetProcAddress(module,"FixtureDisconnect"));
  host=reinterpret_cast<decltype(host)>(GetProcAddress(module,"FixtureHost"));
  assert(connect&&set&&counts&&disconnect&&host);
 }
 Counters get(){Counters c{};counts(&c);return c;}
};
int main(int argc,char** argv){
 init();Client visual(L".\\fixture-visual.dll"),dango(L".\\fixture-dango.dll");
 Client third(L".\\fixture-third.dll");
 assert(third.connect(device())==E_PENDING);
 bool dangoFirst=argc>1&&std::strcmp(argv[1],"dango")==0;
 Client& first=dangoFirst?dango:visual;Client& second=dangoFirst?visual:dango;
 assert(first.connect(device())==S_OK);auto hook=deviceTable[17];assert(hook!=reinterpret_cast<void*>(&devicePresent));
 assert(second.connect(device())==S_OK);assert(deviceTable[17]==hook);assert(first.host()&&!second.host());
 assert(visual.get().created==1&&dango.get().created==1);
 auto present=[](){assert(device()->Present(nullptr,nullptr,nullptr,nullptr)==S_OK);};
 present();assert(copies==0&&devicePresents==1&&shown==100);
 visual.set(TRUE,FALSE);present();assert(copies==2&&shown==101&&back.value==100);
 dango.set(TRUE,FALSE);nested=true;present();nested=false;
 assert(copies==4&&devicePresents==3&&chainPresents==1&&shown==111&&back.value==100);
 assert(visual.get().drawn==2&&dango.get().drawn==1);
 assert(swap()->Present(nullptr,nullptr,nullptr,nullptr,0)==S_OK);
 assert(copies==6&&shown==111&&back.value==100&&chainPresents==2);
 failCopy=true;present();assert(copies==7&&shown==100);
 visual.set(TRUE,TRUE);present();assert(copies==9&&shown==100&&back.value==100);visual.set(TRUE,FALSE);
 D3DPRESENT_PARAMETERS params{};failReset=true;assert(FAILED(device()->Reset(&params)));present();assert(copies==9);
 failReset=false;assert(device()->Reset(&params)==S_OK);present();assert(copies==11&&shown==111);
 assert(visual.get().beforeReset==2&&dango.get().afterReset==2&&resets==2);
 failRestore=true;present();assert(copies==13&&back.value==111);back.value=100;
 failRestore=false;present();assert(copies==13&&shown==100);
 assert(device()->Reset(&params)==S_OK);present();assert(copies==15&&shown==111&&back.value==100);
 assert(third.connect(device())==S_OK&&!third.host());
 third.set(TRUE,FALSE);present();assert(shown==121);
 assert(first.disconnect()==S_OK);present();assert(shown==(dangoFirst?111:120));
 assert(third.disconnect()==S_OK&&third.connect(device())==S_OK);
 assert(third.disconnect()==S_OK);present();assert(copies==21&&shown==(dangoFirst?101:110));
 assert(second.disconnect()==S_OK);present();assert(copies==21&&shown==100&&clean.references==0);
 assert(visual.get().prepared==visual.get().finished&&dango.get().prepared==dango.get().finished);
 std::puts(dangoFirst?"PASS: Dango host, Visual client":"PASS: Visual host, Dango client");
}
