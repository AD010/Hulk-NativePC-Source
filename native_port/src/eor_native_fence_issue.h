#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <atomic>
#include <type_traits>

namespace hulk::eor::xdk {
// USA mapped PPC 82885150..82885174, SHA256
// 69a34c3e56c90c7af1e5b393a2b6362048eefbd19a6a6f81e80c74c4d65fc34a.
// This is also the inverse of the immediate CPU-write branch in 82885958.
// The bit is shared with watchdog/recovery. Never set it to simulate success.
constexpr bool OriginalFenceUsesExternalDelivery(uint32_t external,uint8_t flags) noexcept {
  return external!=0u || !(flags&2u);
}
template<class Word,class Byte>
std::optional<bool> ReadOriginalFenceDeliveryMode(uint32_t device,Word&& word,Byte&& byte) noexcept {
  if(!device || (device&3u) || uint64_t(device)+21536u>0x100000000ull)return {};
  const auto external=word(device+21532u);
  if(!external)return {};
  if(*external)return true; // original short circuit: no flag read
  const auto flags=byte(device+10941u);
  if(!flags)return {};
  return OriginalFenceUsesExternalDelivery(*external,*flags);
}
struct NativeFenceIssueInput {
  uint32_t device=0,packet=0,completion=0,segment=0,cursor=0,ticket=0;
  bool external_delivery=false;
  constexpr bool operator==(const NativeFenceIssueInput&) const noexcept=default;
};
struct NativeFenceIssueStore {uint32_t address=0,value=0;};
struct NativeFenceIssuePlan {
  std::array<NativeFenceIssueStore,15> writes{};
  size_t count=0;
  uint32_t returned=0;
};
constexpr uint32_t NativeFenceTransportAddress(uint32_t address) noexcept {
  return ((address&0x1fffffffu)+((((address>>20u)+512u)&0x1000u)))|2u;
}
// The external branch of USA 82885958 emits cursor first, then ticket.
// Derive the physical pair from the exact same address calculation as the
// recovered issue leaf. A noncontiguous alias boundary is not one lease.
struct NativeFencePhysicalPair {
  uint32_t address=0,cursor_host_word=0,ticket_host_word=0;
  constexpr bool operator==(const NativeFencePhysicalPair&) const noexcept=default;
};
constexpr uint32_t NativeFenceBigEndianHostWord(uint32_t value) noexcept {
  return ((value&0xff000000u)>>24u)|((value&0x00ff0000u)>>8u)|
      ((value&0x0000ff00u)<<8u)|((value&0x000000ffu)<<24u);
}
constexpr std::optional<NativeFencePhysicalPair> PlanNativeFencePhysicalPair(
    uint32_t completion,uint32_t segment,uint32_t cursor,uint32_t ticket) noexcept {
  if(!completion || (completion&3u) || uint64_t(completion)+8u>0x100000000ull)return {};
  const auto ticket_at=NativeFenceTransportAddress(completion);
  const auto cursor_at=NativeFenceTransportAddress(completion+4u);
  constexpr uint32_t physical_size=0x20000000u;
  if((ticket_at&3u)!=2u || (cursor_at&3u)!=2u ||
     (ticket_at&~3u)>physical_size-8u || cursor_at!=ticket_at+4u)return {};
  return NativeFencePhysicalPair{ticket_at&~3u,
      NativeFenceBigEndianHostWord(cursor|(segment&3u)),NativeFenceBigEndianHostWord(ticket)};
}
// Lease must pin both writable words of the authenticated physical arena
// and exclude the original packet writer. It must remain valid until
// both stores complete. No fallible operation is allowed after the first
// store. Caller must gate delivery on the real observed Vulkan fence.
template<class Lease,class Store>
bool DeliverNativeFencePhysicalPair(const NativeFencePhysicalPair& pair,Lease&& acquire,Store&& store) noexcept {
  static_assert(std::is_nothrow_invocable_v<Lease&,uint32_t,size_t>);
  using Result=std::invoke_result_t<Lease&,uint32_t,size_t>;
  using Token=typename Result::value_type;
  static_assert(std::is_nothrow_invocable_v<Store&,Token&,size_t,uint32_t>);
  static_assert(std::is_nothrow_destructible_v<Token>);
  if((pair.address&3u) || pair.address>0x20000000u-8u)return false;
  auto lease=acquire(pair.address,8u);
  if(!lease)return false;
  store(*lease,4u,pair.cursor_host_word);
  std::atomic_thread_fence(std::memory_order_release);
  store(*lease,0u,pair.ticket_host_word);
  return true;
}
// Full scalar side-effect plan for the exact USA fence-issue leaf. The
// legacy transport is isolated here; the logical label is not completion.
// The original immediate CPU branch stores ticket THEN cursor, unlike the
// GPU packet sequence. Production currently delegates that branch to PPC.
constexpr std::optional<NativeFenceIssuePlan> BuildNativeFenceIssuePlan(
    const NativeFenceIssueInput& in) noexcept {
  if(!in.device || (in.device&3u) || uint64_t(in.device)+21536u>0x100000000ull ||
     !in.packet || (in.packet&3u) || uint64_t(in.packet)+40u>UINT32_MAX ||
     uint64_t(in.cursor)+4u!=in.packet || !in.completion || (in.completion&3u) ||
     uint64_t(in.completion)+8u>0x100000000ull)return {};
  // Original caller's live packet, device object and writeback allocation
  // must be distinct. Never commit a partially aliased source transaction.
  const auto overlap=[](uint32_t a,uint64_t size_a,uint32_t b,uint64_t size_b) noexcept {
    return uint64_t(a)<uint64_t(b)+size_b && uint64_t(b)<uint64_t(a)+size_a;
  };
  if(overlap(in.device,21536u,in.packet,40u) || overlap(in.device,21536u,in.completion,8u) ||
     overlap(in.packet,40u,in.completion,8u))return {};
  NativeFenceIssuePlan out;
  const auto put=[&](uint32_t address,uint32_t value) constexpr {out.writes[out.count++]={address,value};};
  const uint32_t cursor=in.cursor|(in.segment&3u);
  put(in.device+13244u,in.segment);
  put(in.device+13240u,in.cursor);
  const std::array<uint32_t,10> transport{0xc0003b00u,0x7fffu,0xc0025800u,3u,
      NativeFenceTransportAddress(in.completion+4u),cursor,
      0xc0025800u,3u,NativeFenceTransportAddress(in.completion),in.ticket};
  for(size_t i=0;i<transport.size();++i)put(in.packet+uint32_t(i)*4u,transport[i]);
  if(!in.external_delivery) {put(in.completion,in.ticket);put(in.completion+4u,cursor);}
  put(in.device+10908u,in.ticket+2u);
  out.returned=in.packet+40u;
  return out;
}
} // namespace hulk::eor::xdk
