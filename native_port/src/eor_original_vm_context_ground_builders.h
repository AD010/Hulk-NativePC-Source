#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulk::eor::source_fields {
// Source-value representation of the initialized parts of the private
// ray-call frame. NOT a binary layout to pass directly to original PPC.
// The three trailing bytes after result_byte68 were not initialized by
// the original; they deliberately have no representation here.
struct OriginalContextGroundRay {
  using U=std::uint32_t;
  std::array<U,5> descriptor{};
  std::array<U,3> from{},to{};
  std::array<U,14> result_float_bits{};
  U result_word56=0u,result_word60=0u,result_word64=0xffffffffu;
  std::uint8_t result_byte68=0u;
  U result_word72=0u;
};
// USA 822B3A88, including the original repeated receiver load after
// virtual8. Preserve the raw low byte of the state, not just bit0.
template<class Ops> std::uint32_t ReadOriginalGroundState(std::uint32_t owner,Ops& ops){
  const auto p=ops.ReadWord(owner+332u);
  if(!p||ops.CallOriginalGroundWord(ops.ReadWord(ops.ReadWord(p)+8u),p)!=1u)return 0u;
  return ops.ReadByte(ops.ReadWord(owner+332u)+73u);
}
// OnGround 8242C568/824314E8; HasGround 8242CD70/82432080; cached
// HulkBuster HasGround helper 82448940. Original finite binary32 domain.
// All virtual calls are explicit typed boundaries; descriptor source must
// be readable for 20 bytes. The collision service itself is not inferred.
template<class Ops> std::uint32_t QueryOriginalContextGround(std::uint32_t owner,bool on_ground,bool cached,Ops& ops){
  using U=std::uint32_t;
  const auto bits=[](float v){return std::bit_cast<U>(v);};
  const auto f=[](U v){return std::bit_cast<float>(v);};
  if(on_ground&&ReadOriginalGroundState(owner,ops))return 1u;
  U zero=0u,method=0u;
  if(cached){
    const auto timer=ops.ReadWord(owner+1604u);zero=ops.ReadWord(0x820005a0u);
    if(f(timer)>f(zero))return ops.ReadByte(owner+1603u);
    method=ops.ReadWord(owner+208u);
  }
  OriginalContextGroundRay ray;
  const auto x=ops.ReadWord(owner+80u),y=ops.ReadWord(owner+84u);
  if(cached)method=ops.ReadWord(method+16u);
  const auto z=ops.ReadWord(owner+88u);
  const auto distance=f(ops.ReadWord(on_ground?0x82001228u:0x82000ce8u));
  ray.from={x,on_ground?bits(f(y)+distance):y,z};
  ray.to={x,bits(f(y)-distance),z};
  if(!cached)method=ops.ReadWord(ops.ReadWord(owner+208u)+16u);
  const auto desc=ops.CallOriginalGroundWord(method,owner+208u);
  for(U i=0;i<5u;++i)ray.descriptor[i]=ops.ReadWord(desc+4u*i);
  if(!on_ground)ray.descriptor[0]&=~0x00180000u;
  ray.descriptor[3]=(ray.descriptor[3]&0x00ffffffu)|0x01000000u;
  U receiver=0u;
  if(cached)receiver=ops.ReadWord(owner+8u);
  else zero=ops.ReadWord(0x820005a0u);
  ray.result_float_bits.fill(zero);
  if(!cached)receiver=ops.ReadWord(owner+8u);
  const auto result=ops.CallOriginalGroundRay(ops.ReadWord(receiver+4u),owner+8u,ray)&255u;
  if(cached){
    ops.WriteByte(owner+1603u,result);
    ops.WriteWord(owner+1604u,ops.ReadWord(0x82000428u));
    return ops.ReadByte(owner+1603u);
  }
  return on_ground?static_cast<U>(result!=0u):result;
}
template<class Ops> bool TryBuildOriginalContextGround(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  bool on_ground=false,cached=false;
  switch(method){
    case 0x8242c568u:case 0x82171ff0u:
    case 0x824314e8u:case 0x82126940u:on_ground=true;break;
    case 0x8242cd70u:case 0x8217fa10u:
    case 0x82432080u:case 0x82128a70u:break;
    case 0x8244b318u:case 0x82140840u:cached=true;break;
    default:return false;
  }
  if constexpr(requires(U a,OriginalContextGroundRay& ray){ops.CallOriginalGroundWord(a,a);ops.CallOriginalGroundRay(a,a,ray);ops.WriteWord(a,a);}){
    const auto owner=ops.ReadWord(frame+12u);
    if(cached){
      const auto attr=ops.ReadWord(frame+4u);
      const auto result=QueryOriginalContextGround(owner,false,true,ops);
      ops.WriteByte(attr+12u,result);return true;
    }
    const auto result=QueryOriginalContextGround(owner,on_ground,false,ops);
    ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);return true;
  }else return false;
}
} // namespace hulk::eor::source_fields
