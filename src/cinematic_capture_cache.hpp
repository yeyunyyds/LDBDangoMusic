#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace dango::cinematic {
 // Negative classification only: live actor properties are never cached here.
 // An entry expires even if its address and serial are reused unexpectedly.
 template<std::size_t N> struct ExcludedClasses {
  struct Entry {uint32_t handle=0,entity=0,networkable=0;uint64_t until=0;};
  std::array<Entry,N> entries{};
  uint32_t epoch=0;
  void begin(uint32_t next){if(epoch!=next){entries={};epoch=next;}}
  bool excludes(std::size_t index,uint32_t handle,uint32_t entity,uint32_t networkable,uint64_t now)const{
   if(index>=N||!entity||!networkable)return false;
   const auto& e=entries[index];
   return e.until>now&&e.until-now<=1000&&e.handle==handle&&e.entity==entity&&e.networkable==networkable;
  }
  void remember(std::size_t index,uint32_t handle,uint32_t entity,uint32_t networkable,uint64_t now){
   if(index<N&&entity&&networkable)entries[index]={handle,entity,networkable,now+1000};
  }
  void forget(std::size_t index){if(index<N)entries[index]={};}
 };
}
