#pragma once
// Read-only Source rendering-context classification for the F7 D3D9 experiment.
// No material creation, queue mutation, flush, or additional engine hooks.
// Based only on the exact already-verified client/materialsystem x86 ABI.
#include "source_camera.hpp"
#include <atomic>
#include <cstdint>
namespace dango::f7_queue_guard {
enum class Mode : unsigned {Unknown,Direct,Queued};
inline std::atomic<bool> unreleaseableContext{false};

inline bool peMatches(HMODULE module){
 using namespace source_camera;
 if(!readable(module,sizeof(IMAGE_DOS_HEADER)))return false;
 const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
 if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<0||
    dos->e_lfanew>1024*1024)return false;
 const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(
     reinterpret_cast<const unsigned char*>(module)+dos->e_lfanew);
 return readable(nt,sizeof(*nt))&&nt->Signature==IMAGE_NT_SIGNATURE&&
        nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386&&
        nt->FileHeader.TimeDateStamp==0x6a440dbf&&
        nt->OptionalHeader.SizeOfImage==0x13d000;
}
inline void* global(uintptr_t address){
 auto p=reinterpret_cast<void**>(address);
 return source_camera::readable(p,sizeof(*p))?*p:nullptr;
}
inline bool knownMaterial(void* obj,uintptr_t base){
 using namespace source_camera;
 if(!readable(obj,sizeof(void*)))return false;
 auto vt=*reinterpret_cast<void***>(obj);
 return reinterpret_cast<uintptr_t>(vt)==base+0x9c824&&
        readable(vt,97*sizeof(void*))&&
        reinterpret_cast<uintptr_t>(vt[96])==base+0xd960&&
        executable(vt[96]);
}
inline Mode inspect(){
 using namespace source_camera;
 if(unreleaseableContext.load(std::memory_order_acquire)||
    !clientModule)return Mode::Unknown;
 auto module=GetModuleHandleW(L"materialsystem.dll");
 if(!peMatches(module))return Mode::Unknown;
 auto m=reinterpret_cast<uintptr_t>(module);
 auto c=reinterpret_cast<uintptr_t>(clientModule);
 auto material=global(c+0x88b7f0),standard=global(c+0x88b7f4);
 if(!knownMaterial(material,m)||!knownMaterial(standard,m))
  return Mode::Unknown;
 using GetContext=void*(__thiscall*)(void*);
 auto ctx=reinterpret_cast<GetContext>(m+0xd960)(material);
 if(!ctx)return Mode::Unknown;
 if(!readable(ctx,sizeof(void*))){
  // The returned pointer may own a reference, but its Release ABI cannot
  // be checked. Avoid acquiring another unreleaseable reference each frame.
  unreleaseableContext.store(true,std::memory_order_release);
  return Mode::Unknown;
 }
 auto vt=*reinterpret_cast<void***>(ctx);
 // This ABI returns an owned reference. Once acquired, never call through
 // an unverified Release vtable slot. Latch off probes if that occurs.
 if(!readable(vt,2*sizeof(void*))||
    reinterpret_cast<uintptr_t>(vt[1])!=m+0x150e0){
  unreleaseableContext.store(true,std::memory_order_release);
  return Mode::Unknown;
 }
 using Release=int(__thiscall*)(void*);
 struct Lease{
  void* ctx;Release release;
  ~Lease(){release(ctx);}
 } lease{ctx,reinterpret_cast<Release>(vt[1])};
 if(!readable(vt,143*sizeof(void*)))return Mode::Unknown;
 const auto address=reinterpret_cast<uintptr_t>(vt);
 const bool direct=address==m+0x9eb6c;
 const bool queued=address==m+0x9bf9c;
 if(!direct&&!queued)return Mode::Unknown;
 const auto method=reinterpret_cast<uintptr_t>(vt[142]);
 if(method!=m+(direct?0x22990:0x23cd0)||!executable(vt[142]))
  return Mode::Unknown;
 using GetQueue=void*(__thiscall*)(void*);
 auto q=reinterpret_cast<GetQueue>(vt[142])(ctx);
 if(direct)return q?Mode::Unknown:Mode::Direct;
 if(!q||!readable(q,sizeof(void*)))return Mode::Unknown;
 return Mode::Queued;
}
} // namespace dango::f7_queue_guard
