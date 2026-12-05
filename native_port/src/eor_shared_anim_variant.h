#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <cassert>

namespace hulk::eor::shared_anim {
// USA 822FD7A0..822FD858 / 822FD9B8..822FD9DC. The stack table
// contains ten handles. Later equal-key entries replace earlier entries
// at the same variant index. Selection compares the reference count as
// SIGNED int32, starts at zero and stops on the first empty slot or the
// first strictly lower count. If neither occurs, it reuses slot zero.
struct VariantSlot {
  std::uint32_t handle=0, references=0;
};
struct VariantChoice {
  bool create=false;
  std::uint32_t index=0,handle=0;
};
inline VariantChoice SelectVariant(const std::array<VariantSlot,10>& slots,
                                   std::uint32_t requested) noexcept {
  const auto count=requested<10u?requested:10u;
  std::int32_t previous=0;
  for(std::uint32_t i=0;i<count;++i) {
    const auto& slot=slots[i];
    if(!slot.handle)return {true,i,0};
    const auto refs=std::bit_cast<std::int32_t>(slot.references);
    if(refs<previous)return {false,i,slot.handle};
    previous=refs;
  }
  return {false,0,slots[0].handle};
}
// USA 822FD8EC..822FD984. Original constants at 820005A0/82000428
// are 0.0/1.0. The difference is unsigned modulo 2^32 before conversion;
// retain the separate single-precision division, addition and wrap.
inline float VariantPhase(std::uint32_t source_variant,std::uint32_t new_variant,
                          std::uint32_t requested,float phase) noexcept {
  assert(requested>0u && requested<=10u);
  const float delta=float(source_variant-new_variant)/float(requested);
  float value=delta+phase;
  if(value<0.f)value+=1.f;
  else if(value>1.f)value-=1.f;
  if(value<0.f)return 0.f;
  if(value>1.f)return 1.f;
  return value;
}
} // namespace hulk::eor::shared_anim
