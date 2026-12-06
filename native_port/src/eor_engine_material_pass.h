#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
// Source-data ABI from HULK_USA_MATERIAL_TABLE_ABI_2026-12-04.md.
// Material state 825F84C0: 1-based selector, 92-byte record, stage
// handle tables at +124/+136. No device/register access is required.
struct EngineMaterialPass {
  uint32_t context=0,state=0,vertex_entry=0,pixel_entry=0;
  uint32_t vertex_object=0,pixel_object=0;
  std::array<std::byte,92> record{};
  std::optional<uint16_t> sampler_write_mask;
};
inline constexpr uint32_t EnginePassWord(const std::byte* p) noexcept {
  return (std::to_integer<uint32_t>(p[0])<<24) |
      (std::to_integer<uint32_t>(p[1])<<16) |
      (std::to_integer<uint32_t>(p[2])<<8) | std::to_integer<uint32_t>(p[3]);
}
// Sampler state writes, NOT the set of sampled texture slots. Preserve
// duplicate writes and the exact sparse-reader fallback of the observer.
template<class Read> inline std::optional<uint16_t> ReadEngineSamplerWrites(
    uint32_t table,uint32_t first,uint32_t count,Read read) noexcept {
  if(count>255u || first>65535u)return {};
  if(!count)return uint16_t{0};
  const uint64_t begin=uint64_t(table)+uint64_t(first)*4u;
  if(!table || begin+uint64_t(count)*4u>(uint64_t{1}<<32))return {};
  std::array<std::byte,255u*4u> records;
  const bool bulk=read(static_cast<uint32_t>(begin),records.data(),count*4u);
  uint16_t mask=0;
  for(uint32_t i=0;i<count;++i) {
    std::array<std::byte,4> record{};
    if(!bulk && !read(static_cast<uint32_t>(begin+uint64_t(i)*4u),
                       record.data(),record.size()))return {};
    const uint32_t slot=std::to_integer<uint8_t>(bulk?records[i*4u]:record[0])&0x7fu;
    if(slot>=16u)return {};
    mask|=uint16_t(1u<<slot);
  }
  return mask;
}
// This is pass selection, not a proof of live shader or texture ownership.
// An unreadable sampler list preserves stage evidence but no sampler mask.
template<class Read> inline std::optional<EngineMaterialPass> ReadEngineMaterialPass(
    uint32_t context,uint32_t state,Read read) noexcept {
  if(!context || context>UINT32_MAX-196u || !state || state>512u)return {};
  const auto word=[&](uint64_t at)->std::optional<uint32_t>{
    if(!at || at>UINT32_MAX-4u)return {};
    std::array<std::byte,4> b{};
    if(!read(static_cast<uint32_t>(at),b.data(),b.size()))return {};
    return EnginePassWord(b.data());
  };
  const auto records=word(uint64_t(context)+112u);
  const auto vs=word(uint64_t(context)+124u),ps=word(uint64_t(context)+136u);
  if(!records || !vs || !ps || !*records || !*vs || !*ps)return {};
  const uint64_t start=uint64_t(*records)+uint64_t(state-1u)*92u;
  if(start>UINT32_MAX-91u)return {};
  EngineMaterialPass out{};
  if(!read(static_cast<uint32_t>(start),out.record.data(),out.record.size()))return {};
  const uint64_t ve=uint64_t(*vs)+8u*std::to_integer<uint8_t>(out.record[84]);
  const uint64_t pe=uint64_t(*ps)+8u*std::to_integer<uint8_t>(out.record[85]);
  const auto vertex=word(ve),pixel=word(pe);
  if(!vertex || !pixel || !*vertex || !*pixel)return {};
  out.context=context;out.state=state;
  out.vertex_entry=static_cast<uint32_t>(ve);out.pixel_entry=static_cast<uint32_t>(pe);
  out.vertex_object=*vertex;out.pixel_object=*pixel;
  const uint32_t count=std::to_integer<uint8_t>(out.record[87]);
  const uint32_t first=(std::to_integer<uint32_t>(out.record[80])<<8) |
      std::to_integer<uint32_t>(out.record[81]);
  const auto table=count?word(uint64_t(context)+196u):std::nullopt;
  out.sampler_write_mask=ReadEngineSamplerWrites(table.value_or(0u),first,count,read);
  return out;
}
} // namespace hulk::eor::native
