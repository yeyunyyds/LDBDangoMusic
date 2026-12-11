// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

// Standalone research wire mirror, matched to LDGF stage witness V1.
// Only scalar metadata; no game-process pointers or GPU resources over IPC.
namespace dango::ldgf_f7 {
constexpr uint32_t Channel=0x4647444c,Type=8,Version=1,AfterScene=1;
#pragma pack(push,4)
struct Witness {
 uint32_t version=Version,stage=AfterScene,epoch=0;
 uint32_t width=0,height=0,thread=0;
 uint64_t serial=0;
 uint32_t flags=1;
};
#pragma pack(pop)
static_assert(sizeof(Witness)==36,"LDGF F7 stage packet V1");
inline bool valid(const Witness& w) noexcept {
 return w.version==Version&&w.stage==AfterScene&&w.flags==1&&
  w.epoch&&w.serial&&w.thread&&
  w.width>=64&&w.height>=64&&w.width<=4096&&w.height<=4096;
}
struct Cadence {
 uint64_t last=0;
 uint32_t attempts=0;
 bool take(uint64_t serial)noexcept{
  if(attempts>=24||!serial||(last&&serial<=last)||
     (last&&serial-last<45))return false;
  last=serial;++attempts;return true;
 }
};
}
