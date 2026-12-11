// SPDX-License-Identifier: MIT
#pragma once
// Research-only, existing post-scene callback observer. No additional hooks.
#include "ldgf_f7_contract.hpp"
#include <windows.h>
#include <unknwn.h>
#include <d3d9.h>

namespace dango::ldgf_f7 {
inline constexpr GUID StreamGuid={0x7e3a7bf2,0xa8c1,0x43d3,
                                  {0xb1,0x65,0x38,0x8f,0xf1,0x2b,0x65,0x02}};
struct IStream : IUnknown {
 virtual HRESULT STDMETHODCALLTYPE Activate(uint32_t version)=0;
 virtual HRESULT STDMETHODCALLTYPE Submit(uint32_t channel,uint32_t type,
                                          const void* bytes,uint32_t size)=0;
};
inline bool publish(IDirect3DDevice9* device,uint32_t epoch,
                    uint32_t width,uint32_t height,uint64_t serial)noexcept{
 if(!device)return false;
 static thread_local Cadence cadence;
 // Throttle even absent Bridge interface. At most 24 QIs and publications.
 if(!cadence.take(serial))return false;
 Witness w{};w.epoch=epoch;w.width=width;w.height=height;
 w.thread=GetCurrentThreadId();w.serial=serial;
 if(!valid(w))return false;
 IStream* stream=nullptr;
 if(FAILED(device->QueryInterface(StreamGuid,
     reinterpret_cast<void**>(&stream)))||!stream)return false;
 const auto activate=stream->Activate(1);
 const auto result=activate==S_OK?
  stream->Submit(Channel,Type,&w,static_cast<uint32_t>(sizeof(w))):E_FAIL;
 stream->Release();
 if(result==S_OK&&cadence.attempts==1)
  OutputDebugStringA("DANGO_LDGF_F7_BRIDGE_PILOT_V1: published\n");
 return result==S_OK;
}
}
