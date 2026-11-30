#pragma once
#include <cstddef>
#include <compare>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <map>
#include <utility>

namespace hulk::eor::havok {
struct ObjectRef {
  uint32_t section=0, offset=0;
  auto operator<=>(const ObjectRef&) const = default;
};
struct TypedGraph {
  ObjectRef root{}, root_type{};
  std::string root_name;
  std::map<ObjectRef,std::string> objects;
  bool root_virtual_witness=false;
};
// Call only with an Inspect/DecodeFixups result from the SAME byte span.
// No guest pointer is dereferenced; all addresses remain section-relative.
// Missing root virtual fixup is reported, never synthesized.
template<class Pack,class Edges,class IsVirtual>
TypedGraph DecodeTypeReferences(std::span<const std::byte> bytes,
    const Pack& pack,const Edges& edges,bool little,IsVirtual is_virtual) {
  const size_t m=pack.header_offset;
  if(m>bytes.size() || bytes.size()-m<40)
    throw std::invalid_argument("Truncated Havok root header");
  const auto u32=[&](size_t p){
    uint32_t value=0;
    for(unsigned i=0;i<4;++i)
      value|=std::to_integer<uint32_t>(bytes[p+i])<<(8*(little?i:3-i));
    return value;
  };
  const auto data=[&](ObjectRef r){
    if(r.section>=pack.section_table.size())
      throw std::invalid_argument("Invalid Havok object section");
    const auto& s=pack.section_table[r.section];
    if(s.absolute_start>bytes.size()-m ||
       s.local_fixups>bytes.size()-m-s.absolute_start || r.offset>=s.local_fixups)
      throw std::invalid_argument("Invalid Havok object offset");
    return bytes.subspan(m+s.absolute_start+r.offset,s.local_fixups-r.offset);
  };
  const auto name=[&](ObjectRef r){
    if(r.section!=0)throw std::invalid_argument("Havok type not in classname section");
    const auto raw=data(r);
    std::string result;
    for(const auto b:raw){
      const auto c=std::to_integer<unsigned char>(b);
      if(!c && !result.empty())return result;
      if(c<33 || c>126 || result.size()==255)break;
      result.push_back(static_cast<char>(c));
    }
    throw std::invalid_argument("Invalid Havok type name");
  };
  TypedGraph out;
  out.root={u32(m+24),u32(m+28)};
  out.root_type={u32(m+32),u32(m+36)};
  if(out.root.section!=1)throw std::invalid_argument("Havok root not in data section");
  (void)data(out.root);
  out.root_name=name(out.root_type);
  for(const auto& e:edges){
    if(!is_virtual(e))continue;
    const ObjectRef object{e.from_section,e.from_offset};
    const ObjectRef type{e.to_section,e.to_offset};
    (void)data(object);
    auto label=name(type);
    const auto [it,inserted]=out.objects.emplace(object,std::move(label));
    if(!inserted)throw std::invalid_argument("Duplicate Havok virtual object reference");
    if(object==out.root){
      if(type!=out.root_type)throw std::invalid_argument("Havok root type disagrees with virtual fixup");
      out.root_virtual_witness=true;
    }
  }
  return out;
}
} // namespace hulk::eor::havok
