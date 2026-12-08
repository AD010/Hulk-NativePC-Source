#pragma once
#include "eor_original_object_event_registry.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <set>
#include <vector>

inline void TestOriginalObjectEventRegistry(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> notified;U next=0x10000u,allocated=0,freed=0;bool reenter=false;
    static void Check(bool ok){if(!ok)std::abort();}
    // Enforce source-address allocation liveness independently of sanitizers.
    void CheckAddress(U a){if(a<0x10000u)return;const auto it=live.upper_bound(a);Check(it!=live.begin());const auto prior=std::prev(it);Check(a>=prior->first&&a-prior->first<prior->second);}
    U ReadWord(U a){CheckAddress(a);if(a>=0x7000u&&a<0x7800u)return m[a];return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){CheckAddress(a);m[a]=v;}
    void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U bucket){Check(n==bucket&&(n==20u||n==28u));const auto a=next;next+=32u;Check(live.emplace(a,n).second);++allocated;return a;}
    void ReleaseVmValue(U a,U n,U b){Check(n==b&&live.at(a)==n);for(U i=0;i<n;i+=4u)m.erase(a+i);live.erase(a);++freed;}
    U Table(U p){if(const auto t=ReadWord(p+4u))return t;const auto t=AllocateVmValue(20u,20u);for(U i=0;i<20u;i+=4u)WriteWord(t+i,0u);WriteWord(p+4u,t);return t;}
    void Insert(U p,U kind,U target){const auto t=Table(p);OriginalOwnerRegistryStorage<Ops> tree(*this);const auto n=tree.InsertRegistryEntry(t,kind,target,1u);Check(n!=0u);Check(tree.InsertRegistryEntry(t+8u,target,n,1u)!=0u);}
    void ResetOwnerReference(U a){Check(a==0x8000u&&ReadWord(a)==0x2000u);UnregisterOriginalObjectEventWithRegistry(0x2000u,0u,a,0x7400u,*this);WriteWord(a,0u);}
    void CallOriginalObjectEvent(U method,U target,U owner,U kind){Check(method==0x1111u&&owner==0x2000u&&kind==2u&&target>=0x3000u&&target<0x3800u);notified.push_back(target);if(reenter)UnregisterOriginalObjectEventWithRegistry(owner,kind,target,0x7400u,*this);}
    U VerifyBranch(U n,U parent,U low,U high,std::set<U>& seen){if(!n)return 1u;Check(live.at(n)==28u&&seen.insert(n).second);const auto key=ReadWord(n+20u),tag=ReadWord(n+8u)&3u;Check(key>=low&&key<=high&&tag<=1u&&(ReadWord(n+8u)&~3u)==parent);const auto left=ReadWord(n),right=ReadWord(n+4u);if(tag==1u){if(left)Check((ReadWord(left+8u)&3u)==0u);if(right)Check((ReadWord(right+8u)&3u)==0u);}if(left)Check(key>low);if(right)Check(key<high);const auto a=VerifyBranch(left,n,low,left?key-1u:high,seen),b=VerifyBranch(right,n,right?key+1u:low,high,seen);Check(a==b);return a+U(tag==0u);}
    std::set<U> VerifyTree(U t){const auto root=ReadWord(t+4u),head=ReadWord(t);Check(bool(root)==bool(head));if(root)Check((ReadWord(root+8u)&3u)==0u);std::set<U> branches,all;VerifyBranch(root,0u,0u,0xffffffffu,branches);U previous=0u,key=0u;for(auto n=head;n;n=ReadWord(n+16u)){Check(live.at(n)==28u&&all.insert(n).second);const U k=ReadWord(n+20u),tag=ReadWord(n+8u)&3u;Check(!previous||key<=k);if(previous)Check(ReadWord(n+12u)==previous);if(tag==2u)Check(previous&&key==k&&!branches.contains(n));else Check(branches.contains(n));previous=n;key=k;}if(head)Check(ReadWord(head+12u)==previous);return all;}
    void VerifyObject(U p){const auto t=ReadWord(p+4u);if(!t)return;Check(live.at(t)==20u&&!ReadWord(t+16u));const auto a=VerifyTree(t),b=VerifyTree(t+8u);Check(a.size()==b.size());std::set<U> indexed;for(auto r:b){const auto n=ReadWord(r+24u);Check(a.contains(n)&&indexed.insert(n).second&&ReadWord(r+20u)==ReadWord(n+24u));}}
  };
  const auto check=Ops::Check;constexpr U p=0x2000u;
  for(U mode=0;mode<64u;++mode){
    Ops o;o.reenter=bool(mode&1u);o.m={{p,0x82063538u},{p+4u,0u},{0x4000u+40u,0x1111u},{0x8000u,p}};
    std::array<U,8> listeners{};for(U i=0;i<8u;++i){listeners[i]=0x3000u+0x100u*i;o.WriteWord(listeners[i],0x4000u);o.WriteWord(listeners[i]+4u,0u);}
    // Vary insertion order and duplicate key promotion across both indexes.
    U rng=mode+1u;for(U i=7u;i>0u;--i){rng=rng*1664525u+1013904223u;std::swap(listeners[i],listeners[rng%(i+1u)]);}
    o.Insert(p,0u,0x8000u);
    for(U i=0;i<8u;++i){const auto l=listeners[i];o.Insert(p,2u,l);o.Insert(p,3u+i,l);o.Insert(l,1u,p);o.VerifyObject(p);o.VerifyObject(l);}
    // Remove one subscription from the primary tree and verify its
    // reciprocal remains while another nonzero/non-one event exists.
    for(U i=0;i<4u;++i){UnregisterOriginalObjectEventWithRegistry(p,3u+i,listeners[i],0x7400u,o);o.VerifyObject(p);o.VerifyObject(listeners[i]);check(o.ReadWord(listeners[i]+4u)!=0u);}
    DestroyOriginalObjectEventsWithRegistry(p,{0x7000u,0x7100u,0x7200u},o);
    check(o.ReadWord(p)==0x82001288u&&!o.ReadWord(p+4u)&&!o.ReadWord(0x8000u)&&o.notified.size()==8u);
    check(std::set<U>(o.notified.begin(),o.notified.end()).size()==8u);
    for(U l:listeners)check(!o.ReadWord(l+4u));
    check(o.live.empty()&&o.allocated==o.freed);
  }
}
