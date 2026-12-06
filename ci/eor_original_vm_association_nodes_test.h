#pragma once
#include "eor_original_vm_association_nodes.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmAssociationNodes() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> destroyed;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;}
    void DestroyAssociationTable(U a,U b){destroyed.insert(destroyed.end(),{a,b});}
  } ops;
  constexpr U owner=0x2000u,table=0x3000u,list=table+16u;
  constexpr U a=0x5000u,b=0x5040u,c=0x5080u,d=0x50c0u;
  constexpr U first=0x6000u,second=0x6020u,third=0x6040u;
  constexpr U output=0x7000u,iterator=0x7004u,scratch=0x7008u;
  ops.m={{owner+4u,table},{table,a},{table+12u,a},{list,0u},
    {a,b},{a+4u,c},{a+16u,d},{a+20u,0x80000000u},{a+24u,0x8000u},
    {b,0u},{b+4u,0u},{b+16u,a},{b+20u,1u},{b+24u,0x8020u},
    {c,0u},{c+4u,0u},{c+16u,0u},{c+20u,0xffffffffu},{c+24u,0x8040u},
    {d,0u},{d+4u,0u},{d+16u,c},{d+20u,0x80000000u},{d+24u,0x8060u},
    {0x8014u,0u},{0x8034u,1u},{0x8054u,0u},{0x8074u,2u},
    {first,a},{first+4u,1u},{first+8u,0u},{first+12u,0u},
    {second,d},{second+4u,1u},{second+8u,0u},{second+12u,0u},
    {third,d},{third+4u,0u},{third+8u,0u},{third+12u,0u},
    {output,0u},{iterator,0u},{scratch,0u}};
  check(FindOriginalAssociationEntry(table+8u,1u,output,ops)==b && ops.m.at(output)==0x8020u);
  check(FindOriginalAssociationEntry(table+8u,0xffffffffu,0u,ops)==c);
  check(FindOriginalAssociationOfType(owner,2u,0x80000000u,output,iterator,scratch,ops)==1u);
  check(ops.m.at(output)==0x8060u && ops.m.at(iterator)==d);
  check(!FindOriginalAssociationOfType(owner,1u,0x80000000u,output,iterator,scratch,ops));
  check(ops.m.at(output)==0x8060u && ops.m.at(iterator)==d);
  AppendOriginalAssociationObserver(list,first,ops);
  AppendOriginalAssociationObserver(list,second,ops);
  AppendOriginalAssociationObserver(list,third,ops);
  check(ops.m.at(first+8u)==third && ops.m.at(third+8u)==second);
  RepairOriginalAssociationObservers(owner,a,ops);check(ops.m.at(first)==d);
  RepairOriginalAssociationObservers(owner,d,ops);
  check(!ops.m.at(first) && !ops.m.at(second) && ops.m.at(third)==c);
  EraseOriginalAssociationObserver(list,second,ops);
  check(ops.m.at(first+12u)==third && ops.m.at(third+8u)==first);
  EraseOriginalAssociationObserver(list,first,ops);check(ops.m.at(list)==third && ops.m.at(third+8u)==third);
  EraseOriginalAssociationObserver(list,third,ops);check(!ops.m.at(list));
  RetireEmptyOriginalAssociationTable(owner,ops);check(ops.destroyed.empty());
  ops.m.at(table)=0u;RetireEmptyOriginalAssociationTable(owner,ops);
  check(!ops.m.at(owner+4u) && (ops.destroyed==std::vector<U>{table,1u}));
}
