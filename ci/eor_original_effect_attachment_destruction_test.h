#pragma once
#include "eor_original_effect_attachment_destruction.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalEffectAttachmentDestruction(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,refs;std::vector<U> calls;bool replace=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m[a]=v;}
    void ReleaseVmValue(U a,U n,U b){Check(live.at(a)==n&&((n==352u&&b==34u)||(n==64u&&b==11u)||(n==88u&&b==35u)));live.erase(a);calls.push_back(n);}
    U CallOriginalAttachmentQuery(U,U){std::abort();}
    void UnregisterOriginalEffectEvent(U a,U b){Check(a==0x4000u&&!b);calls.push_back(1u);}
    void EraseOriginalAttachmentEntry(U table,U key){Check(table==0x82e7900cu&&key==0x4000u&&calls.back()==1u);calls.push_back(2u);}
    void SetOwnerReference(U a,U b){Check(!b);refs.erase(a);WriteWord(a,b);}
    void ResetOwnerReference(U a){SetOwnerReference(a,0u);}
    void CallOriginalAttachmentVirtual(U f,U p,U a){Check(a==0x2000u&&p==0x3000u);calls.push_back(f);if(f==0x1111u&&replace)WriteWord(a+184u,0x80000000u);}
    void CallOriginalAttachmentDetached(U,U){std::abort();}
    void RemoveOriginalDestroyedChild(U a,U b){Check(a==0x6000u&&b==0x2000u);calls.push_back(3u);}
    void DestroyOriginalObjectChildren(U a){Check(a==0x2000u);calls.push_back(4u);}
    void UnlinkOriginalObjectResource(U a,U b){Check(a==0x8000u&&b==0x2000u);calls.push_back(5u);}
    void DestroyOriginalObjectProperties(U a){Check(a==0x7000u);calls.push_back(6u);}
    void RemoveOriginalObjectSound(U a,U b){Check(a==0x9000u&&b==0x2000u);calls.push_back(7u);}
    void RemoveOriginalDestroyedWorldObject(U a,U b){Check(a==0x9100u&&b==0x2000u);calls.push_back(8u);}
    void ClearOriginalObjectTree(U a){Check(a==0x82e67b5cu);calls.push_back(9u);}
    void DestroyOriginalObjectEvents(U a){Check(a==0x2000u&&ReadWord(a)==0x82063538u&&ReadWord(a+8u)==0x8206350cu&&refs.empty());calls.push_back(10u);}
  };
  const auto check=Ops::Check;constexpr U p=0x2000u;
  for(U mode=0;mode<128u;++mode){
    Ops o;const bool owner=bool(mode&2u),effect=bool(mode&4u),aux=bool(mode&32u);o.replace=bool(mode&64u);
    const U flags=((mode>>3u)&3u)*0x40000000u|0x20000000u;
    o.m={{p,0x8206b770u},{p+176u,owner?0x3000u:0u},{p+192u,effect?0x4000u:0u},{p+184u,flags},{0x8206b770u+432u,0x82130840u},{0x82068480u+408u,0x825ee5f0u},{0x3000u,0x5000u},{0x5000u+232u,0x1111u},{0x5000u+224u,0x2222u},{0x5000u+228u,0x3333u},{p+116u,aux?0x6000u:0u},{p+124u,aux?0x7000u:0u},{0x7008u,0x8000u},{0x82e67fb8u,aux?0x9000u:0u},{p+96u,aux?0x9100u:0u},{p+164u,aux?0xa000u:0u},{p+168u,aux?0xa100u:0u},{0x82e67b50u,1u},{p+160u,0u}};
    if(owner)o.refs[p+176u]=0x3000u;
    if(effect)o.refs[p+192u]=0x4000u;
    o.live[p]=352u;if(aux){o.live[0x7000u]=88u;o.live[0xa000u]=64u;o.live[0xa100u]=64u;}
    std::vector<U> expected;
    if(effect)expected.insert(expected.end(),{1u,2u});
    if(owner){expected.push_back(0x1111u);const U updated=o.replace?0x80000000u:flags;if(updated&0x80000000u)expected.push_back(0x2222u);else if(updated&0x40000000u)expected.push_back(0x3333u);}
    if(aux)expected.insert(expected.end(),{3u,4u,5u,6u,88u,7u,8u,64u,64u});
    expected.insert(expected.end(),{9u,10u});if(mode&1u)expected.push_back(352u);
    check(DestroyOriginalEffectAttachment(p,mode,o)==p);
    check(o.calls==expected&&o.refs.empty()&&o.live.size()==U(!(mode&1u))&&!o.ReadWord(0x82e67b50u));
    check(!o.ReadWord(p+176u)&&!o.ReadWord(p+192u)&&!o.ReadWord(p+124u));
  }
}
