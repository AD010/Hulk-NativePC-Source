#pragma once
#include <cstdint>
namespace hulkpc::texturecache {
constexpr uint32_t Default=0xffffffffu, NonPow2=0xfffffffeu, FromFile=0xfffffffdu;
struct LoadRequest { uint32_t width,height,levels,format; };
struct ImageShape { uint32_t width,height,levels,format; };
inline bool RewriteDimension(uint32_t request,uint32_t original,uint32_t target,uint32_t& out) {
  if(request==Default || request==NonPow2 || request==FromFile) {out=request;return true;}
  if(request!=original)return false;
  out=target;return true;
}
inline bool UpgradeRequest(const LoadRequest& request,const ImageShape& original,
                           const ImageShape& target,LoadRequest& out,bool includeSameResolution=false) {
  if(!original.width || !original.height || !original.levels ||
     target.width<original.width || target.height<original.height ||
     (!includeSameResolution && target.width==original.width && target.height==original.height) ||
     target.levels<original.levels || target.format!=original.format ||
     uint64_t(target.width)*original.height!=uint64_t(target.height)*original.width)return false;
  LoadRequest result=request;
  if(!RewriteDimension(request.width,original.width,target.width,result.width) ||
     !RewriteDimension(request.height,original.height,target.height,result.height))return false;
  if(request.format!=0 && request.format!=FromFile && request.format!=original.format)return false;
  if(request.levels!=0 && request.levels!=Default && request.levels!=FromFile) {
    // A deliberate single-level request must not acquire extra levels.
    if(request.levels!=original.levels || (request.levels==1 && target.levels!=1))return false;
    result.levels=target.levels;
  }
  out=result;return true;
}
}
