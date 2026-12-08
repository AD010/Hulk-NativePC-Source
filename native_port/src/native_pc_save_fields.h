#pragma once
// Native value capture for the four original game-variable registries.
// Not a complete save serializer; other record types have distinct owners.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace hulk::save::fields {
enum class Type : uint32_t { Float=0, Bool=1, Int=2 };
struct Field {
  uint32_t id=0;
  Type type=Type::Float;
  uint32_t bits=0; // binary32/int bits, or a canonical boolean byte
  bool operator==(const Field&) const = default;
};
using Tables=std::array<std::vector<Field>,4>; // serialized order, NOT extent count order
inline constexpr size_t kMaxFields=65536u;
inline bool Valid(std::span<const Field> table) noexcept {
  if(table.size()>kMaxFields)return false;
  for(size_t i=0;i<table.size();++i) {
    const auto& f=table[i];
    if(i && table[i-1].id>=f.id)return false;
    if(f.type!=Type::Float && f.type!=Type::Bool && f.type!=Type::Int)return false;
    if(f.type==Type::Bool && f.bits>1u)return false;
  }
  return true;
}
inline uint32_t Word(const std::byte* b,bool big) noexcept {
  uint32_t v=0;
  for(unsigned i=0;i<4u;++i)v|=uint32_t(std::to_integer<uint8_t>(b[i]))<<(8u*(big?3u-i:i));
  return v;
}
// PC 4C09D0 and USA 822FC298 emit [name hash, value word].
// The typed registration at PC 4C0800/4C08A0 and USA 822FC050/
// 822FC118 establishes the bool byte at +0 and the scalar type at +12.
// Never copy the other three bytes of a guest bool into a new PC file.
inline std::optional<std::vector<std::byte>> EncodePc(std::span<const Field> table) {
  if(!Valid(table))return {};
  std::vector<std::byte> out(table.size()*8u);
  const auto put=[&](size_t at,uint32_t word) {
    for(unsigned i=0;i<4u;++i)out[at+i]=std::byte((word>>(8u*i))&255u);
  };
  for(size_t i=0;i<table.size();++i) {
    put(i*8u,table[i].id);put(i*8u+4u,table[i].bits);
  }
  return out;
}
// A registered type schema is mandatory. The old format itself has no
// type tags. PC 4C07A0 ignores missing keys, but a native full-state load
// must not silently lose progress: require exact schema and count here.
// Ignore original bool padding, not its first byte; reject noncanonical
// bool values rather than silently reinterpret them.
inline std::optional<std::vector<Field>> DecodePc(std::span<const std::byte> bytes,
    std::span<const Field> schema) {
  if(!Valid(schema) || bytes.size()!=schema.size()*8u)return {};
  std::vector<Field> result(schema.begin(),schema.end());
  for(size_t i=0;i<result.size();++i) {
    const auto* p=bytes.data()+i*8u;
    if(Word(p,false)!=result[i].id)return {};
    result[i].bits=result[i].type==Type::Bool?std::to_integer<uint8_t>(p[4]):Word(p+4,false);
  }
  if(!Valid(result))return {};
  return result;
}
// Original USA 8230CCA8 and 8230A830 call the list writer in this order.
// Callback reads exact bytes or fails. Caller MUST hold the original
// state owner's quiescence guarantee; repeated capture is a rejection
// check, not a substitute for thread synchronization.
template<class Read>
std::optional<Tables> CaptureUsa(Read&& read) noexcept try {
  struct Pin {uint32_t address,size;uint64_t fnv;};
  constexpr std::array<Pin,6> pins{{
    {0x822fc298u,60u,0xd9dce743e0aa7e2cull},
    {0x822fbfe0u,108u,0xdf22bc8ba3ec9604ull},
    {0x822fc050u,196u,0x3aad0addfe381928ull},
    {0x822fc118u,384u,0xce79f7ca42ae8742ull},
    {0x8230cca8u,616u,0xfcb460ff0a28b7f2ull},
    {0x8230a830u,164u,0xb6fb725e402d5b43ull}
  }};
  std::array<std::byte,616> scratch{};
  for(const auto& pin:pins) {
    if(!read(pin.address,scratch.data(),pin.size))return {};
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<pin.size;++i)h=(h^std::to_integer<uint8_t>(scratch[i]))*0x100000001b3ull;
    if(h!=pin.fnv)return {};
  }
  constexpr std::array<uint32_t,4> heads{0x82e53b18u,0x82e53b30u,0x82e53b68u,0x82e53b78u};
  const auto readable=[](uint32_t address,size_t size) {
    return address!=0u && !(address&3u) && uint64_t(address)+size<=0x100000000ull;
  };
  const auto capture=[&]()->std::optional<Tables> {
    Tables out;
    for(size_t t=0;t<heads.size();++t) {
      std::array<std::byte,4> head{};
      if(!read(heads[t],head.data(),head.size()))return {};
      uint32_t node=Word(head.data(),true);
      while(node) {
        // Monotonic IDs also reject cycles, even if a node is revisited.
        if(out[t].size()==kMaxFields || !readable(node,28u))return {};
        std::array<std::byte,12> link{}; // node +16 next, +20 key, +24 value
        if(!read(node+16u,link.data(),link.size()))return {};
        const auto key=Word(link.data()+4u,true),object=Word(link.data()+8u,true);
        if(!readable(object,16u))return {};
        std::array<std::byte,16> value{};
        if(!read(object,value.data(),value.size()))return {};
        const auto id=Word(value.data()+4u,true),type=Word(value.data()+12u,true);
        if(key!=id || type>2u || (!out[t].empty() && out[t].back().id>=id))return {};
        const auto bits=type==1u?uint32_t(std::to_integer<uint8_t>(value[0])):Word(value.data(),true);
        if(type==1u && bits>1u)return {};
        out[t].push_back({id,static_cast<Type>(type),bits});
        node=Word(link.data(),true);
      }
    }
    return out;
  };
  auto first=capture();
  if(!first || capture()!=first)return {};
  return first;
} catch(...) {return {};}
} // namespace hulk::save::fields
