#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace hulk::save::missions {
// Recovered 12-byte EoR Mission state records. The first two flags have
// opposite bit numbering in the original x86 and PPC implementations.
// The other bits and seven tail bytes remain unclassified: reject them
// rather than treating unknown state as padding in a cross-platform save.
struct Record {
  uint32_t id=0;
  bool first=false,second=false;
  bool operator==(const Record&) const = default;
};
inline constexpr size_t kStride=12, kMaximumRecords=65536;
enum class Order { Pc, Usa };
inline std::optional<std::vector<Record>> Decode(std::span<const std::byte> bytes,Order order) {
  if((order!=Order::Pc && order!=Order::Usa) || bytes.size()%kStride ||
     bytes.size()/kStride>kMaximumRecords)return {};
  const bool big=order==Order::Usa;
  const unsigned first=big?0x80u:1u,second=big?0x40u:2u;
  std::vector<Record> out;
  std::unordered_set<uint32_t> seen;
  out.reserve(bytes.size()/kStride);seen.reserve(bytes.size()/kStride);
  for(size_t p=0;p<bytes.size();p+=kStride) {
    uint32_t id=0;
    for(unsigned i=0;i<4;++i)id|=uint32_t(std::to_integer<uint8_t>(bytes[p+i]))<<(8u*(big?3u-i:i));
    const unsigned flags=std::to_integer<uint8_t>(bytes[p+4]);
    if(!id || !seen.insert(id).second || (flags&~(first|second)))return {};
    for(size_t i=5;i<kStride;++i)if(bytes[p+i]!=std::byte{0})return {};
    out.push_back({id,(flags&first)!=0,(flags&second)!=0});
  }
  return out;
}
inline std::optional<std::vector<std::byte>> EncodePc(std::span<const Record> records) {
  if(records.size()>kMaximumRecords)return {};
  std::vector<std::byte> out(records.size()*kStride);
  std::unordered_set<uint32_t> seen;
  seen.reserve(records.size());
  for(size_t i=0;i<records.size();++i) {
    const auto& r=records[i];const size_t p=i*kStride;
    if(!r.id || !seen.insert(r.id).second)return {};
    for(unsigned b=0;b<4;++b)out[p+b]=std::byte((r.id>>(8u*b))&255u);
    out[p+4]=std::byte((r.first?1u:0u)|(r.second?2u:0u));
  }
  return out;
}
// Retail reader consumes its registered record count/order. Projection
// requires an independently supplied target catalog; never silently
// discard a set flag from an Xbox-exclusive mission. NativePC can retain
// every registered mission via EncodePc without this retail restriction.
inline std::optional<std::vector<Record>> ProjectRetail(std::span<const Record> source,
                                                        std::span<const uint32_t> target) {
  if(source.size()>kMaximumRecords || target.size()>kMaximumRecords)return {};
  std::unordered_map<uint32_t,Record> remaining;
  remaining.reserve(source.size());
  for(const auto& r:source)if(!r.id || !remaining.emplace(r.id,r).second)return {};
  std::vector<Record> out;out.reserve(target.size());
  for(uint32_t id:target) {
    const auto it=remaining.find(id);
    if(it==remaining.end())return {};
    out.push_back(it->second);remaining.erase(it);
  }
  for(const auto& entry:remaining)if(entry.second.first || entry.second.second)return {};
  return out;
}
} // namespace hulk::save::missions
