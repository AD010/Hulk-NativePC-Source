#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// 821FC6D8 and fifteen byte-identical original handlers. Registered as
// IsTargeting in the BrucePickup etc. groups. The bound owner at frame+12
// and output attribute at frame+4 must be live. No notification here.
template<class Ops> void BuildOriginalContextIsTargeting(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u),attribute=ops.ReadWord(frame+4u);
  ops.WriteByte(attribute+12u,ops.ReadWord(owner+1408u)!=0u);
}
// 821FB548: observed signed weapon classification to reference identifier.
// No symbolic meaning for individual numeric enum values is inferred.
inline constexpr std::uint32_t OriginalContextWeaponIdentifier(std::uint32_t kind){
  switch(kind){case 1u:return 0xbadd16ecu;case 2u:return 0xee6b156eu;case 3u:return 0xcbf5af55u;case 5u:return 0x8d65b8efu;default:return kind>=7u&&kind<=9u?0x0ccb9819u:0xe19aa417u;}
}
// 821FC6F8 GetWeaponType. Default result published before virtual calls.
// First callback may update frame+4; reload it before the second, as PPC
// does. The receiver and saved result attribute must remain live.
template<class Ops> void BuildOriginalContextGetWeaponType(std::uint32_t frame,Ops& ops){
  const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u);
  ops.WriteWord(attr+12u,0xe19aa417u);
  const auto p=ops.ReadWord(owner+1656u);if(!p)return;
  const auto q=ops.CallContextWeaponObject(ops.ReadWord(ops.ReadWord(p)+80u),p);if(!q)return;
  const auto vtable=ops.ReadWord(q),out=ops.ReadWord(frame+4u);
  const auto kind=ops.CallContextWeaponKind(ops.ReadWord(vtable+8u),q);
  ops.WriteWord(out+12u,OriginalContextWeaponIdentifier(kind));
}
} // namespace hulk::eor::source_fields
