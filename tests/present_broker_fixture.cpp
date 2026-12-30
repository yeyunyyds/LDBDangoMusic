#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#if BROKER_TEST_ID == 3
#include "present_broker/client.hpp"
#else
#include "present_broker/runtime.hpp"
#endif
#ifndef BROKER_TEST_ID
#error BROKER_TEST_ID required
#endif
struct FixtureSurface {void** table;int value;LONG references;};
struct Counters {unsigned created,beforeReset,afterReset,prepared,drawn,finished,outcome;};
static Counters counters{};
#if BROKER_TEST_ID == 3
static l4npresent::Subscriber endpoint;
#else
static l4npresent::Endpoint endpoint;
#endif
static bool wanted=false,failDraw=false;
static BOOL WINAPI enter(void*){return TRUE;}
static void WINAPI leave(void*){}
static HRESULT WINAPI prepare(void*,const l4npresent::Frame*){++counters.prepared;return wanted?S_OK:S_FALSE;}
static HRESULT WINAPI draw(void*,const l4npresent::Draw* d){++counters.drawn;reinterpret_cast<FixtureSurface*>(d->back)->value+=BROKER_TEST_ID==1?1:10;return failDraw?E_FAIL:S_OK;}
static void WINAPI finish(void*,std::uint32_t outcome){++counters.finished;counters.outcome=outcome;}
static HRESULT WINAPI created(void*,IDirect3DDevice9*){++counters.created;return S_OK;}
static HRESULT WINAPI beforeReset(void*,IDirect3DDevice9*,const D3DPRESENT_PARAMETERS*,BOOL){++counters.beforeReset;return S_OK;}
static HRESULT WINAPI afterReset(void*,IDirect3DDevice9*,HRESULT,BOOL){++counters.afterReset;return S_OK;}
extern "C" __declspec(dllexport) HRESULT FixtureConnect(IDirect3DDevice9* d){
 const l4npresent::Client c{sizeof(c),l4npresent::Version,BROKER_TEST_ID,nullptr,&enter,&leave,&prepare,&draw,&finish,&created,&beforeReset,&afterReset};
 return endpoint.connect(c,d);
}
extern "C" __declspec(dllexport) void FixtureSet(BOOL drawWanted,BOOL fail){wanted=drawWanted!=FALSE;failDraw=fail!=FALSE;}
extern "C" __declspec(dllexport) void FixtureCounts(Counters* c){*c=counters;}
extern "C" __declspec(dllexport) HRESULT FixtureDisconnect(){return endpoint.disconnect();}
extern "C" __declspec(dllexport) BOOL FixtureHost(){
#if BROKER_TEST_ID == 3
return FALSE;
#else
return endpoint.host?TRUE:FALSE;
#endif
}
