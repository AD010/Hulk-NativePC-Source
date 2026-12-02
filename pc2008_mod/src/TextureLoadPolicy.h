#pragma once
#include <cstdint>
namespace hulkpc::texturecache {
constexpr uint32_t Default=0xffffffffu, NonPow2=0xfffffffeu, FromFile=0xfffffffdu;
struct LoadRequest { uint32_t width,height,levels,format; };
struct ImageShape { uint32_t width,height,levels,format; };
// D3DX_DEFAULT and zero request a complete chain, not just the DDS levels.
// Never create synthetic levels or silently shorten that engine request.
constexpr uint32_t FullMipCount(uint32_t width,uint32_t height) noexcept {
  if(!width || !height)return 0;
  uint32_t count=1;
  while(width>1 || height>1) {
    width=width>1?width/2:1;
    height=height>1?height/2:1;
    ++count;
  }
  return count;
}
constexpr bool CanLoadAuthoredMipChain(uint32_t requested,const ImageShape& shape) noexcept {
  const uint32_t full=FullMipCount(shape.width,shape.height);
  if(!shape.levels || shape.levels>full)return false;
  if(requested==0 || requested==Default)return shape.levels==full;
  return requested==FromFile || requested==shape.levels;
}
constexpr bool IsPowerOfTwo(uint32_t n) noexcept {return n && !(n&(n-1));}
// The conditional NPOT exception in D3D9 does not permit BC/DXT textures.
constexpr bool SupportsNativeBcShape(const ImageShape& shape,bool requirePow2,
    bool squareOnly,bool mipmaps,uint32_t maxAspectRatio) noexcept {
  if(!shape.width || !shape.height || !shape.levels)return false;
  if(requirePow2 && (!IsPowerOfTwo(shape.width) || !IsPowerOfTwo(shape.height)))return false;
  if(squareOnly && shape.width!=shape.height)return false;
  if(!mipmaps && shape.levels>1)return false;
  if(maxAspectRatio && (uint64_t(shape.width)>uint64_t(shape.height)*maxAspectRatio ||
      uint64_t(shape.height)>uint64_t(shape.width)*maxAspectRatio))return false;
  return true;
}
// Requests with a source-info output may be using it for resource bookkeeping.
// A same-shape replacement preserves that contract. HD substitutions with
// preserved original logical metadata require an explicit experiment.
constexpr bool AllowsSourceInfoReplacement(bool hasInfo,bool allowHd,
    const ImageShape& original,const ImageShape& target) noexcept {
  return !hasInfo || allowHd ||
    (original.width==target.width && original.height==target.height &&
     original.levels==target.levels && original.format==target.format);
}
// D3DX_SKIP_DDS_MIP_LEVELS encodes a deliberate top-mip skip in bits 27-31.
// D3DX_DEFAULT is a separate sentinel, not a request to skip 31 levels.
inline bool HasExplicitMipSkip(uint32_t filter) noexcept {
  return filter!=Default && (filter&0xf8000000u)!=0;
}
inline bool RewriteDimension(uint32_t request,uint32_t original,uint32_t target,uint32_t& out) {
  if(request==0 || request==Default || request==NonPow2 || request==FromFile) {out=request;return true;}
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
