#pragma once
#include "eor_original_object_event_teardown.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalObjectEventTeardown(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> notifications,cleared,erased,freed;bool drop=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    // Logical root-first chain model only; concrete RB-tree backend separate.
    void EraseOriginalEventTreeNode(U tree,U node){Check(ReadWord(tree)==node&&ReadWord(tree+4u)==node);const auto next=ReadWord(node+16u);WriteWord(tree,next);WriteWord(tree+4u,next);erased.push_back(node);}
    void ClearOriginalEventTree(U a){cleared.push_back(a);WriteWord(a,0u);WriteWord(a+4u,0u);}
    void ReleaseVmValue(U p,U n,U b){Check(n==20u&&b==20u&&live.at(p)==20u);live.erase(p);freed.push_back(p);}
    void CallOriginalObjectEvent(U f,U l,U p,U k){Check(f==0x1111u&&l==0x3000u&&p==0x2000u&&k==2u);notifications.push_back(k);if(drop){WriteWord(p+4u,0u);live.erase(0x4000u);}}
    void ResetOwnerReference(U a){Check(a==0x3000u);notifications.push_back(0u);}
  };
  constexpr U p=0x2000u,l=0x3000u,table=0x4000u,n=0x5000u,n2=0x5100u,r=0x6000u,r2=0x6100u,other=0x8000u,on=0x9000u,orr=0xa000u,cursor=0x5500u,s=0x7000u;
  const auto check=Ops::Check;
  for(U mode=0;mode<32u;++mode){
    Ops o;const bool keep=bool(mode&1u),existing=bool(mode&2u),same=bool(mode&4u),reciprocal=bool(mode&8u),match=bool(mode&16u);
    o.m={{p+4u,table},{table,n},{table+4u,n},{table+8u,r},{table+12u,r},{table+16u,existing?cursor:0u},
      {n+20u,match?2u:3u},{n+16u,keep?n2:0u},{n2+20u,2u},{n2+16u,0u},{r+20u,l},{r+24u,n},{r+16u,keep?r2:0u},{r2+20u,l},{r2+24u,n2},{r2+16u,0u},
      {cursor,n},{cursor+4u,U(same)},{cursor+12u,0u},{l+4u,reciprocal?other:0u},{other,on},{other+4u,on},{other+8u,orr},{other+12u,orr},{other+16u,0u},{on+20u,1u},{on+16u,0u},{orr+20u,p},{orr+24u,on},{orr+16u,0u}};
    o.live[table]=20u;if(reciprocal)o.live[other]=20u;
    // With keep, the first node must be the matching node; the nonmatching
    // root case uses a different requested kind to keep this tree model valid.
    if(!match)o.WriteWord(n2+20u,3u);
    UnregisterOriginalObjectEvent(p,2u,l,s,o);
    if(!match){check(o.erased.empty()&&o.freed.empty()&&o.ReadWord(p+4u)==table);continue;}
    check(o.erased.size()==2u+2u*U(!keep&&reciprocal)&&o.erased[0]==n&&o.erased[1]==r);
    check(o.ReadWord(p+4u)==(keep?table:0u)&&o.ReadWord(l+4u)==(reciprocal&&keep?other:0u));
    check(o.freed.size()==U(!keep)+U(!keep&&reciprocal));
    if(existing)check(o.ReadWord(cursor)==(keep?n2:0u));
    if(keep)check(o.ReadWord(table)==n2&&o.ReadWord(table+8u)==r2);
  }
  for(U mode=0;mode<16u;++mode){
    Ops o;const bool has=bool(mode&1u),two=bool(mode&2u),existing=bool(mode&4u);o.drop=bool(mode&8u);
    o.m={{p,0x82063538u},{p+4u,has?table:0u},{table,n},{table+4u,n},{table+16u,existing?cursor:0u},
      {n+20u,2u},{n+24u,l},{n+16u,two?n2:0u},{n+0u,0u},{n2+20u,2u},{n2+24u,l},{n2+16u,0u},
      {l,0x3100u},{0x3128u,0x1111u},{l+4u,0u},{cursor,0u},{cursor+8u,cursor},{cursor+12u,0u}};
    if(has)o.live[table]=20u;
    DestroyOriginalObjectEventsNative(p,{s,s+16u,s+32u},o);
    check(o.ReadWord(p)==0x82001288u&&!o.ReadWord(p+4u)&&o.live.empty());
    check(o.notifications.size()==(has?1u+U(two&&!o.drop):0u));
    check(o.freed.size()==U(has&&!o.drop));
    if(has&&!o.drop){check(o.cleared==std::vector<U>{table+8u,table}&&o.ReadWord(table+16u)==(existing?cursor:0u));if(existing)check(o.ReadWord(cursor+8u)==cursor&&!o.ReadWord(cursor+12u));}
  }
}
