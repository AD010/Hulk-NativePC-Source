#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// USA 82885BC0..82885C00 (end exclusive), mapped PPC SHA256:
// 9bf019ba0ce2d89e5d23b342e43759a755c0f87c2a0a570419398bf67af65bd8.
// cmplw and sub implement unsigned modular 32-bit distances from the
// current issued counter. Equality with the first issued read is pending.
// This calculation neither consumes PM4 nor signals GPU completion.
// A genuine completion value must be supplied by the owning service.
constexpr bool OriginalFencePending(uint32_t requested,uint32_t first_issued,
    uint32_t issued,uint32_t completed) noexcept {
  return requested==first_issued ||
      uint32_t(issued-requested)<uint32_t(issued-completed);
}
// Shared guarded big-endian CPU read. This has no GPU side effects.
template<class Reader>
std::optional<uint32_t> ReadOriginalFenceWord(uint32_t address,Reader& read) noexcept {
  if(!address || (address&3u) || uint64_t(address)+4u>0x100000000ull)return {};
  std::array<std::byte,4> b{};
  if(!read(address,b.data(),b.size()))return {};
  return (uint32_t(std::to_integer<uint8_t>(b[0]))<<24) |
         (uint32_t(std::to_integer<uint8_t>(b[1]))<<16) |
         (uint32_t(std::to_integer<uint8_t>(b[2]))<<8) |
          uint32_t(std::to_integer<uint8_t>(b[3]));
}
// USA 82885C00..82885CC4: zero ticket returns before touching the
// device. Otherwise the first comparison uses pointer, issued, completed
// in that order. A pending ticket may require real GPU submission/IRQ;
// only the proven already-completed branch is safe to replace here.
template<class Reader>
std::optional<bool> ReadOriginalFenceWaitSatisfied(uint32_t device,uint32_t ticket,
    Reader&& read) noexcept {
  if(!ticket)return true;
  if(!device || (device&3u) || uint64_t(device)+10912u>0x100000000ull)return {};
  const auto pointer=ReadOriginalFenceWord(device+10896u,read);
  if(!pointer)return {};
  const auto issued=ReadOriginalFenceWord(device+10908u,read);
  if(!issued)return {};
  const auto completed=ReadOriginalFenceWord(*pointer,read);
  if(!completed)return {};
  return uint32_t(*issued-ticket)>=uint32_t(*issued-*completed);
}
// USA 82886530..82886590: when the segment cursor is already at
// start-4, the branch skips Kick. Only that no-kick path is native.
// A nonempty segment must retain the real submission operation.
template<class Reader>
std::optional<bool> ReadOriginalFenceOutstandingWithoutKick(uint32_t device,
    Reader&& read) noexcept {
  if(!device || (device&3u) || uint64_t(device)+14932u>0x100000000ull)return {};
  const auto start=ReadOriginalFenceWord(device+14928u,read);
  if(!start)return {};
  const auto cursor=ReadOriginalFenceWord(device+48u,read);
  if(!cursor || *cursor!=uint32_t(*start-4u))return {};
  const auto pointer=ReadOriginalFenceWord(device+10896u,read);
  if(!pointer)return {};
  const auto issued=ReadOriginalFenceWord(device+10908u,read);
  if(!issued)return {};
  const auto completed=ReadOriginalFenceWord(*pointer,read);
  if(!completed)return {};
  return uint32_t(*issued-*completed)>2u;
}
// Source adapter: preserve the exact order and conditional reads of the
// original leaf. Do not manufacture a completion value on read failure.
template<class Reader>
std::optional<bool> ReadOriginalFencePending(uint32_t requested,Reader&& read) noexcept {
  const auto word=[&](uint32_t address){return ReadOriginalFenceWord(address,read);};
  const auto slot=word(0x83100adcu);
  if(!slot)return {};
  const auto device=word(*slot);
  if(!device || !*device || uint64_t(*device)+10912u>0x100000000ull)return {};
  const auto first=word(*device+10908u);
  if(!first)return {};
  if(requested==*first)return true;
  const auto address=word(*device+10896u);
  if(!address)return {};
  const auto issued=word(*device+10908u);
  if(!issued)return {};
  const auto completed=word(*address);
  if(!completed)return {};
  return OriginalFencePending(requested,*first,*issued,*completed);
}
} // namespace hulk::eor::xdk
