#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B1C88: initialize twenty type metadata/name pairs in the
// original order; other table entries are NOT cleared here. Identities
// refer to source-width memory, not host addresses or native factories.
template<class Ops> std::uint32_t InitializeOriginalVmTypeTables(Ops& ops){
  constexpr std::uint32_t writes[][2]={
    {0x82ed21bcu,0x82ed3df0u},{0x82ed21c0u,0x82ed29ccu},
    {0x82ed20fcu,0x82ed3630u},{0x82ed220cu,0x82ed3660u},
    {0x82ed21e8u,0x82ed3e20u},{0x82ed21d0u,0x82ed2964u},
    {0x82ed21f0u,0x82ed2a4cu},{0x82ed25bcu,0x82072540u},
    {0x82ed21f8u,0x82ed2db4u},{0x82ed25c0u,0x82000560u},
    {0x82ed21c4u,0x82ed313cu},{0x82ed24fcu,0x82054c14u},
    {0x82ed21dcu,0x82ed2998u},{0x82ed260cu,0x82046828u},
    {0x82ed21ccu,0x82ed3e54u},{0x82ed25e8u,0x82072554u},
    {0x82ed21ecu,0x82ed2ea8u},{0x82ed25d0u,0x82000490u},
    {0x82ed2200u,0x82ed2e74u},{0x82ed21d8u,0x82ed3e88u},
    {0x82ed25f0u,0x82072564u},{0x82ed25f8u,0x82072570u},
    {0x82ed25c4u,0x82047d3cu},{0x82ed25dcu,0x820004f8u},
    {0x82ed25ccu,0x8207257cu},{0x82ed25ecu,0x82072588u},
    {0x82ed2600u,0x82001d5cu},{0x82ed25d8u,0x8207259cu},
    {0x82ed2204u,0x82ed35e8u},{0x82ed2604u,0x82027318u},
    {0x82ed2210u,0x82ed2e0cu},{0x82ed2610u,0x82000f3cu},
    {0x82ed2214u,0x82ed3db8u},{0x82ed2614u,0x82072538u},
    {0x82ed2220u,0x82ed2a00u},{0x82ed2620u,0x8204730cu},
    {0x82ed21c8u,0x82ed3104u},{0x82ed25c8u,0x82072590u},
    {0x82ed21f4u,0x82ed2e40u},{0x82ed25f4u,0x820011c0u}
  };
  for(const auto& write:writes)ops.WriteWord(write[0],write[1]);
  return 20u;
}
// USA 82C12298 startup wrapper; returned count occupies the word after
// the name table. Do not infer that the rest of either table is valid.
template<class Ops> void InitializeOriginalVmTypeTablesStartup(Ops& ops){
  ops.WriteWord(0x82ed2838u,InitializeOriginalVmTypeTables(ops));
}
// USA 826B46B0: normalized group identifier, not attribute-name CRC
// 826B4648. Use original initialized CRC table, including digit seed.
template<class Ops> std::uint32_t HashOriginalContextGroupName(std::uint32_t name,Ops& ops){
  const auto first=ops.ReadByte(name);
  auto state=first>=48u&&first<=57u?ops.ReadWord(0x82e30ee8u)^0x00ffffffu:0xffffffffu;
  for(auto c=first;c;c=ops.ReadByte(++name)){
    if(c>=97u&&c<=122u)c-=32u;
    else if(!((c>=65u&&c<=90u)||(c>=48u&&c<=57u)))c=95u;
    state=(state>>8u)^ops.ReadWord(0x82e30c68u+4u*((state^c)&255u));
  }
  return ~state;
}
// USA 822B3E78: register a fresh group at the head. Only +0,+4,+28
// change; +8..+27 are initialized separately by original startup code.
// Re-registering a group already in the chain is invalid (can form cycle).
template<class Ops> std::uint32_t RegisterOriginalContextGroup(std::uint32_t name,std::uint32_t group,std::uint32_t records,Ops& ops){
  const auto id=HashOriginalContextGroupName(name,ops);
  ops.WriteWord(group+4u,records);ops.WriteWord(group,id);
  ops.WriteWord(group+28u,ops.ReadWord(0x82e51e3cu));
  ops.WriteWord(0x82e51e3cu,group);return group;
}
} // namespace hulk::eor::source_fields
