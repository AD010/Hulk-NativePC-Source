#pragma once
#include "eor_native_segment_completion.h"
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
// USA 82885958..82885A40, mapped PPC SHA256:
// 87f3f1d12320205e6360d605f65c9f9e72329381db5407f82a838b10684dd241.
// 82885974/7C/84/90 load the pointer, segment, cursor, and ticket.
// 8288599C/A4 retain the segment/cursor; 828859A8 computes the second
// writeback word. Observe before and corroborate after the original call.
// The two memory words are NOT written by this reader.
struct OriginalFenceIssueWords {
  uint32_t ticket=0;
  gpu::OriginalFenceWritebackIdentity writeback{};
};
// Exactly one direct BL to 82885958 was found in the mapped USA image:
// 828863A8 in 828862A0. The caller forms r4 = device->cursor + 4 at
// 828862B4..BC, then moves it to r4 at 828863A0. No wrapped pointer
// or indirect/unknown callsite is authority to attach a native label.
constexpr bool OriginalFenceIssueCallMatches(uint64_t lr,uint32_t packet,
    const OriginalFenceIssueWords& words) noexcept {
  return lr==0x828863acull && words.writeback.Valid() && packet && !(packet&3u) &&
      uint64_t(words.writeback.cursor)+4u==packet && uint64_t(packet)+40u<=UINT32_MAX;
}
template<class Reader>
std::optional<OriginalFenceIssueWords> ReadOriginalFenceIssueWords(uint32_t device,
    Reader&& read) noexcept {
  if(!device || (device&3u) || uint64_t(device)+14924u>0x100000000ull)return {};
  const auto pointer=ReadOriginalFenceWord(device+10896u,read);
  if(!pointer || !gpu::OriginalFenceWritebackIdentity{*pointer,0,0}.Valid())return {};
  const auto segment=ReadOriginalFenceWord(device+14920u,read);
  if(!segment)return {};
  const auto cursor=ReadOriginalFenceWord(device+48u,read);
  if(!cursor)return {};
  const auto ticket=ReadOriginalFenceWord(device+10908u,read);
  if(!ticket)return {};
  return OriginalFenceIssueWords{*ticket,{*pointer,*segment,*cursor}};
}
template<class Reader>
bool ConfirmOriginalFenceIssueWords(uint32_t device,const gpu::OriginalFenceWritebackIdentity& words,
    Reader&& read) noexcept {
  if(!device || (device&3u) || uint64_t(device)+13248u>0x100000000ull || !words.Valid())return false;
  const auto segment=ReadOriginalFenceWord(device+13244u,read);
  if(!segment || *segment!=words.segment)return false;
  const auto cursor=ReadOriginalFenceWord(device+13240u,read);
  if(!cursor || *cursor!=words.cursor)return false;
  const auto pointer=ReadOriginalFenceWord(device+10896u,read);
  return pointer && *pointer==words.address;
}
// The USA issue method emits ten words at its incoming r4 and returns
// r4+40. The GPU address is the low 29 bits plus the E0000000 alias
// adjustment, exactly the srwi/addi/rlwinm/add at 82885988..C0 and
// 828859D0..E4. Keep all physical packet details in this import check.
constexpr uint32_t OriginalFencePacketAddress(uint32_t address) noexcept {
  return ((address&0x1fffffffu)+((((address>>20u)+512u)&0x1000u)))|2u;
}
template<class Reader>
bool ConfirmOriginalFenceIssuePacket(const OriginalFenceIssueWords& words,
    uint32_t packet,uint32_t returned,Reader&& read) noexcept {
  if(!packet || (packet&3u) || uint64_t(packet)+40u>UINT32_MAX ||
     returned!=packet+40u || !words.writeback.Valid())return false;
  std::array<std::byte,40> bytes{};
  if(!read(packet,bytes.data(),bytes.size()))return false;
  const std::array<uint32_t,10> expected{0xc0003b00u,0x7fffu,0xc0025800u,3u,
      OriginalFencePacketAddress(words.writeback.address+4u),words.writeback.EncodedCursor(),
      0xc0025800u,3u,OriginalFencePacketAddress(words.writeback.address),words.ticket};
  for(size_t i=0;i<expected.size();++i) {
    uint32_t actual=0;
    for(size_t j=0;j<4u;++j)actual=(actual<<8u)|std::to_integer<uint8_t>(bytes[i*4u+j]);
    if(actual!=expected[i])return false;
  }
  return true;
}
// USA 82885C00..82885CC4, mapped PPC SHA256:
// 8c7682146c4d7626116da5c44705e7bf82d7a7f57aae047efd9f0ae63fdacac6.
// Return true only for original side-effect-free returns, NOT necessarily
// a completed GPU ticket. At 82885C48..50 the current issued ticket with
// nonzero device+13232 returns without Kick, profiling or a wait.
// A required Kick or blocking loop stays with its original owning service.
// Preserve both ordered comparison reads, since the completion pointer
// and issued counter may change between them.
template<class Reader>
std::optional<bool> ReadOriginalFenceWaitSatisfied(uint32_t device,uint32_t ticket,
    Reader&& read) noexcept {
  if(!ticket)return true;
  if(!device || (device&3u) || uint64_t(device)+10912u>0x100000000ull)return {};
  const auto compare=[&]() noexcept -> std::optional<bool> {
    const auto pointer=ReadOriginalFenceWord(device+10896u,read);
    if(!pointer)return {};
    const auto issued=ReadOriginalFenceWord(device+10908u,read);
    if(!issued)return {};
    const auto completed=ReadOriginalFenceWord(*pointer,read);
    if(!completed)return {};
    return uint32_t(*issued-ticket)>=uint32_t(*issued-*completed);
  };
  const auto first=compare();
  if(!first || *first)return first;
  const auto current=ReadOriginalFenceWord(device+10908u,read);
  if(!current)return {};
  if(ticket==*current) {
    if(uint64_t(device)+13236u>0x100000000ull)return {};
    const auto mode=ReadOriginalFenceWord(device+13232u,read);
    if(!mode)return {};
    // Zero mode would execute 82886428 before the second comparison.
    // No speculative post-Kick state or completion may be fabricated.
    return *mode!=0u;
  }
  return compare();
}
// USA 8287B230..8287B304, mapped PPC SHA256:
// 6c79db9a7b4618666ee129338931eeab70b6eeaf01c82b2accdef67f0528050c.
// The watchdog reads the real guest thread clock via r13+256 -> +88;
// 828AB210 independently rereads that TLS pointer for thread ID +332.
// Return only when the original path makes no state changes. Any clock
// reset, completion change, timeout or recovery stays with the real owner.
template<class Reader>
std::optional<bool> ReadOriginalGpuWatchdogNoMutation(uint32_t watchdog,uint32_t tls,Reader&& read) noexcept {
  if(!watchdog || (watchdog&3u) || uint64_t(watchdog)+16u>0x100000000ull)return {};
  const auto device=ReadOriginalFenceWord(watchdog,read);
  if(!device || !*device || (*device&3u) || uint64_t(*device)+11008u>0x100000000ull)return {};
  std::byte flags{};
  if(!read(*device+10941u,&flags,1u))return {};
  if(std::to_integer<uint8_t>(flags)&2u)return false;
  if(!tls || (tls&3u) || uint64_t(tls)+260u>0x100000000ull)return {};
  const auto clock_thread=ReadOriginalFenceWord(tls+256u,read);
  if(!clock_thread || !*clock_thread || uint64_t(*clock_thread)+92u>0x100000000ull)return {};
  const auto pointer=ReadOriginalFenceWord(*device+10896u,read);
  if(!pointer)return {};
  const auto previous=ReadOriginalFenceWord(watchdog+8u,read);
  if(!previous)return {};
  const auto now=ReadOriginalFenceWord(*clock_thread+88u,read);
  if(!now)return {};
  const auto completed=ReadOriginalFenceWord(*pointer,read);
  if(!completed || *completed!=*previous)return {};
  const auto id_thread=ReadOriginalFenceWord(tls+256u,read);
  if(!id_thread || !*id_thread || uint64_t(*id_thread)+336u>0x100000000ull)return {};
  const auto id=ReadOriginalFenceWord(*id_thread+332u,read);
  if(!id)return {};
  const auto owner=ReadOriginalFenceWord(*device+10888u,read);
  if(!owner)return {};
  if(*owner==*id) {
    const auto reset=ReadOriginalFenceWord(*device+11004u,read);
    if(!reset || *reset)return {};
  }
  const auto start=ReadOriginalFenceWord(watchdog+12u,read);
  if(!start || uint32_t(*now-*start)>=5000u)return {};
  return true;
}
// USA 82885B20..82885BC0, mapped PPC SHA256:
// 393d4c2c70e11d0b8ce23d9abbb245fbe1b11657c3a5cb6917fce3e15e8c199a.
// Unlike 82885C00, zero is not a special case. Global device lookup
// precedes the ordered completion-pointer/issued/completed reads.
// Only the completed interval skips construction of the watchdog at
// 82885B60 and destruction at 82885BA0. Keep the real blocking branch.
template<class Reader>
std::optional<bool> ReadOriginalGlobalFenceWaitSatisfied(uint32_t ticket,Reader&& read) noexcept {
  const auto slot=ReadOriginalFenceWord(0x83100adcu,read);
  if(!slot)return {};
  const auto device=ReadOriginalFenceWord(*slot,read);
  if(!device || !*device || uint64_t(*device)+10912u>0x100000000ull)return {};
  const auto pointer=ReadOriginalFenceWord(*device+10896u,read);
  if(!pointer)return {};
  const auto issued=ReadOriginalFenceWord(*device+10908u,read);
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
// USA 828865C8..82886640, mapped PPC SHA256:
// df93ed33095d5f2e9c024ad8cc4da478f352042fbbe7193035acee8e30b9bf58.
// Zero returns zero. A current issued ticket requires the authentic Kick
// at 82886604; no prediction of the post-Kick counter is permitted.
// Otherwise the second issued read and unsigned subtract-with-carry
// determine the returned pending bit. This leaf has no GPU side effects.
template<class Reader>
std::optional<bool> ReadOriginalFencePollWithoutKick(uint32_t requested,Reader&& read) noexcept {
  if(!requested)return false;
  const auto slot=ReadOriginalFenceWord(0x83100adcu,read);
  if(!slot)return {};
  const auto device=ReadOriginalFenceWord(*slot,read);
  if(!device || !*device || uint64_t(*device)+10912u>0x100000000ull)return {};
  const auto first=ReadOriginalFenceWord(*device+10908u,read);
  if(!first || requested==*first)return {};
  const auto pointer=ReadOriginalFenceWord(*device+10896u,read);
  if(!pointer)return {};
  const auto issued=ReadOriginalFenceWord(*device+10908u,read);
  if(!issued)return {};
  const auto completed=ReadOriginalFenceWord(*pointer,read);
  if(!completed)return {};
  return uint32_t(*issued-requested)<uint32_t(*issued-*completed);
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
