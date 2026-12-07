#pragma once
#include "depth_calibration_policy.hpp"
#include <array>
namespace dango::native_scene {
// A bounded list of actual depth-writing shader matrices for a canonical RT/DS pair.
// Neither draw order nor majority vote grants authority to a matrix.
struct Candidates {
 struct Item {Matrix4 matrix{};unsigned count=0;};
 std::array<Item,8> items{};unsigned used=0;bool overflow=false;
 void add(const Matrix4& matrix){
  for(unsigned i=0;i<used;++i)if(depth_calibration::same(items[i].matrix,matrix)){++items[i].count;return;}
  if(used==items.size()){overflow=true;return;}
  items[used++]={matrix,1};
 }
 bool corroborate(const Matrix4& native,const CameraPose& pose,depth_calibration::Delta& result)const{
  if(overflow)return false;
  depth_calibration::Projection np{};if(!depth_calibration::projection(native,np))return false;
  unsigned count=0;result={};
  for(unsigned i=0;i<used;++i){
   const auto& item=items[i];depth_calibration::Projection sp{};
   if(!depth_calibration::projection(item.matrix,sp)||!depth_calibration::sameProjection(np,sp))continue;
   auto delta=depth_calibration::compare(native,item.matrix,pose);
   if(delta.valid==9&&delta.xy<=.0005f&&delta.z<=.0001f){count+=item.count;result.xy=std::max(result.xy,delta.xy);result.z=std::max(result.z,delta.z);result.valid=9;}
  }
  return count>=2;
 }
};
}
