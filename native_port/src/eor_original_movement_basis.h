#pragma once
#include "eor_original_vm_context_lookup.h"
#include <array>
#include <bit>
#include <cmath>
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 825AF650 specialized to InputAxisData and the original call
// (ref, name, 40, 0, 0). The original empty pair is at 82E67A78.
// Valid nonnull nested metadata is required when a chain exists.
template<class Ops> std::uint32_t FindOriginalMovementBasisRecord(std::uint32_t ref,Ops& ops){
  using U=std::uint32_t;
  if(!ops.ReadWord(ref+4u)||ops.ReadWord(ref+8u)!=0xffffffffu)return 0x82e67a78u;
  const auto object=[&](U entry){const auto token=ops.ReadWord(entry);return token?ops.ReadWord(token&1u?token&~1u:ops.ReadWord(token)):0u;};
  for(auto entry=ops.ReadWord(ref+12u);entry;entry=ops.ReadWord(object(entry)+12u)){
    auto name=ops.ReadWord(object(entry));U key=0x8200fb54u;
    for(;;){const auto c=ops.ReadByte(name),k=ops.ReadByte(key);if(c!=k)break;if(!c)return ref;++name;++key;}
  }
  return 0x82e67a78u;
}
// USA 825AE888 on a local descriptor pair. Do not cache the backing
// token, which can change between original resolutions.
template<class Ops> std::uint32_t ResolveOriginalMovementBasisRecord(std::uint32_t desc,std::uint32_t offset,Ops& ops){
  if(!desc)return 0u;
  const auto token=ops.ReadWord(desc+28u);return (token&1u?token&~1u:ops.ReadWord(token))+offset;
}
// USA 8229CAE0 and nested 8229C5A8/826BDAA8/826BD808. Source matrix
// fields are binary32. The third input pointer is unused in this body.
// Local matrix/reference scratch has no escaped address. Descriptor
// retention/release correspond to 825CC048/825CBFD0 (resource services).
// No raw host casts, finite binary32 and round-to-nearest-even.
template<class Ops> void TransformOriginalMovementAxesNative(std::uint32_t basis,std::uint32_t a,std::uint32_t b,std::uint32_t,
    std::uint32_t x,std::uint32_t y,std::uint32_t z,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U p){return std::bit_cast<float>(ops.ReadWord(p));};
  const auto w=[&](U p,float v){ops.WriteWord(p,std::bit_cast<U>(v));};
  std::array<float,16> m{};
  const auto identity=f(0x82000428u),initial_zero=f(0x820005a0u);
  m.fill(initial_zero);for(auto i:{0u,5u,10u,15u})m[i]=identity;
  const auto zero=f(0x820005a0u);float sign=f(0x82000428u);
  m[5]=zero;m[6]=sign;m[9]=sign;m[10]=zero;
  const auto record=FindOriginalMovementBasisRecord(basis+4u,ops);
  // 825AE918 swaps the record pair, 8229D288 copies and retains it.
  const auto desc=ops.ReadWord(record+4u),offset=ops.ReadWord(record);
  if(desc)ops.RetainOriginalMovementDescriptor(desc);
  const auto resolve=[&](){return ResolveOriginalMovementBasisRecord(desc,offset,ops);};
  if(!resolve()){
    w(z,zero);w(y,zero);w(x,zero);
    if(desc)ops.ReleaseOriginalMovementDescriptor(desc);
    return;
  }
  const auto object=ops.ReadWord(ops.ReadWord(basis));
  const auto read_matrix=[&](U p){for(U i=0;i<16u;++i)m[i]=f(p+4u*i);};
  if(object){
    if(ops.ReadWord(resolve()+20u)==1u){
      const auto manager=ops.ReadWord(object+96u),camera=manager?ops.ReadWord(manager+1832u):0u;
      if(camera){
        read_matrix(ops.ReadWord(ops.ReadWord(camera)+316u)+176u);
        if(ops.ReadByte(basis+52u))read_matrix(basis+64u);
        for(U i=0;i<16u;++i)w(basis+64u+4u*i,m[i]);
        sign=f(0x820005d0u);
      }
    }else if(ops.ReadWord(resolve()+20u)==2u)read_matrix(object+32u);
  }
  const float ax=f(a),az=f(b);
  // 8229C5A8: the first lane accumulates z then y, then w, then x;
  // other lanes accumulate y then x, then z, then w. W and Y are zero,
  // but do not remove those products (signed-zero behavior matters).
  const float vx=std::fma(ax,m[0],std::fma(m[12],zero,std::fma(m[4],zero,m[8]*az)));
  const float vy=std::fma(m[13],zero,std::fma(m[9],az,std::fma(m[1],ax,m[5]*zero)));
  const float vz=std::fma(m[14],zero,std::fma(m[10],az,std::fma(m[2],ax,m[6]*zero)));
  // Original paired projections load global vector components in order
  // z of first, y of first, y of second, x of first, x of second, z of second.
  const auto project=[&](U row,float scale,U first,U second){
    const float p=m[row]*scale,q=m[row+1]*scale,r=m[row+2]*scale;
    const float fz=f(first+8u),fy=f(first+4u),sy=f(second+4u),fx=f(first),sx=f(second),sz=f(second+8u);
    return std::array<float,2>{std::fma(p,fx,std::fma(q,fy,r*fz)),std::fma(p,sx,std::fma(q,sy,r*sz))};
  };
  float ox=zero,oy=zero,oz=zero;
  if(ops.ReadWord(resolve()+24u)==1u){const auto p=project(4u,vy,0x82e31090u,0x82e310a8u);ox=p[0]+vx;oz=std::fma(vz,sign,p[1]);}
  else if(ops.ReadWord(resolve()+24u)==2u){const auto p=project(8u,vz,0x82e31090u,0x82e3109cu);ox=std::fma(vx,sign,p[0]);oy=p[1]+vy;}
  else if(ops.ReadWord(resolve()+24u)==3u){const auto p=project(0u,vx,0x82e310a8u,0x82e3109cu);oy=std::fma(vz,sign,p[0]);oz=p[1]+oy;}
  else {ox=vx;oy=vy;oz=vz;}
  w(x,f(x)+ox);w(y,f(y)+oy);w(z,f(z)+oz);
  if(desc)ops.ReleaseOriginalMovementDescriptor(desc);
}
} // namespace hulk::eor::source_fields
