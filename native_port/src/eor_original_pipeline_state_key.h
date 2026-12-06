#pragma once
#include "eor_xdk_guest_constants.h"
namespace hulk::eor::xdk {
constexpr uint32_t EffectiveVariantDepth(uint32_t depth) noexcept {
  // XDK RB_DEPTHCONTROL: depth enable/write/compare, stencil enable,
  // front ops, and back ops only when two-sided stencil is enabled.
  uint32_t mask=2u; // depth enable itself
  if(depth&2u)mask|=0x74u;
  if(depth&1u)mask|=(depth&0x80u)?0xffffff81u:0x000fff81u;
  return depth&mask;
}
constexpr uint32_t EffectiveVariantStencilMask(uint32_t depth,uint32_t ref_mask,
                                               bool back) noexcept {
  if(!(depth&1u) || (back && !(depth&0x80u)))return 0u;
  // Reference is dynamic per Draw. Shared read/write masks are immutable.
  return ref_mask&0x00ffff00u;
}
static_assert(EffectiveVariantDepth(0xfffffffcu)==0u);
static_assert(EffectiveVariantDepth(0xfffffffeu)==0x76u);
static_assert(EffectiveVariantDepth(0xffffff7du)==0x000fff01u);
static_assert(EffectiveVariantDepth(0xffffffffu)==0xfffffff7u);
static_assert(EffectiveVariantStencilMask(1u,0x12abcd34u,false)==0x00abcd00u);
static_assert(EffectiveVariantStencilMask(1u,0x12abcd34u,true)==0u);
static_assert(EffectiveVariantStencilMask(0x81u,0x12abcd34u,true)==0x00abcd00u);
static_assert(EffectiveVariantStencilMask(0u,0xffffffffu,false)==0u);
// This key describes only immutable pipeline state. The caller still
// derives and validates the full original snapshot before using it.
// Physical target identity and extent are owned by the target graph;
// shader blend constants are set independently on each Draw.
inline std::optional<std::array<uint32_t,20>> OriginalFixedPipelineStateKey(
    const OriginalXdkFixedGraphicsState& source,uint32_t count,bool original_rect_list=false) noexcept {
  if(!source.original_guest_device || count>4u)return {};
  constexpr std::array<uint32_t,11> registers{
      0x2000u,0x2001u,0x2002u,0x2104u,0x210cu,0x210du,0x2200u,0x2201u,0x2202u,0x2204u,0x2205u};
  std::array<uint32_t,20> key{};
  for(size_t i=0;i<registers.size();++i) {
    const auto value=source.ReadOriginalXenosRegister(registers[i]);
    if(!value)return {};
    key[i]=*value;
  }
  if(key[3]&~0xffffu)return {};
  if(!count) {
    // Match the detached D24S8 depth/stencil PSO admission rule. A
    // zero-color pass still needs its real depth/alpha/raster state.
    // Do not alias a color-writing or float24 pass to this variant.
    if(key[3] || !(key[6]&3u) || (key[2]&(1u<<16u)) || (key[8]&0x10u))return {};
    key[1]=0; // unbound color format
    key[7]=0; // unbound color blend equation
  }
  key[3]&=(1u<<(4u*count))-1u;
  // The native PSO derives sample count from RB_SURFACE_INFO, never
  // pitch or original EDRAM addresses. Depth format retains its bit;
  // each color slot retains its effective format and blend equations.
  key[0]&=3u<<16u;
  key[2]&=1u<<16u;
  for(uint32_t slot=0;slot<count;++slot) {
    const auto state=ReadOriginalColorSlotState(source,slot);
    if(!state)return {};
    const size_t color=slot==0u?1u:11u+2u*(slot-1u);
    const size_t blend=slot==0u?7u:12u+2u*(slot-1u);
    key[color]=state->format;
    key[blend]=state->blend;
  }
  key[17]=count;
  if(original_rect_list && (key[10]&(1u<<13u))) {
    const auto scale=source.ReadOriginalXenosRegister(0x2380u);
    const auto offset=source.ReadOriginalXenosRegister(0x2381u);
    if(!scale || !offset)return {};
    key[18]=*scale;key[19]=*offset;
  }
  const auto raw_depth=key[6];
  key[4]=EffectiveVariantStencilMask(raw_depth,key[4],true);
  key[5]=EffectiveVariantStencilMask(raw_depth,key[5],false);
  key[6]=EffectiveVariantDepth(raw_depth);
  return key;
}
} // namespace hulk::eor::xdk
