#pragma once
#include "eor_native_special_request_admission.h"
#include <cstdlib>
#include <map>

template<bool GuardPublication=false> inline void TestNativeSpecialRequestCompletion(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,lock=0u,loads=0u,publishes=0u,destroys=0u;bool fail_node=false;
    static void Check(bool v){if(!v)std::abort();}
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return ReadWord(a)>>24u;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b);if(n==28u&&fail_node){fail_node=false;return 0u;}const auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    void CallOriginalDisposalDescriptorRelease(U d){ReleaseVmValue(d&~1u,12u,12u);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&a==0x82e68588u&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(a==lock);lock=0u;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&p==0x30000u);if(f==1u)++publishes;else if(f==2u)++destroys;else Check(f==3u);}
  };
  constexpr U owner=0x82e68584u,key=123u,resource=0x30000u;
  for(U mode=0;mode<(GuardPublication?64u:32u);++mode){
    Ops o;const bool retained=mode&1u,hit=mode&2u,cancel=mode&4u,fail=mode&8u,other=mode&16u,oom=mode&32u;
    o.m={{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{resource,0x31000u},{resource+8u,owner},{resource+12u,key},{resource+16u,1u},{0x31028u,1u},{0x3103cu,2u},{0x31040u,3u}};
    OriginalOwnerRegistryStorage<Ops> tree(o);OriginalDisposalResourceServices<Ops> resources(o);
    if(hit)Ops::Check(tree.InsertRegistryEntry(owner+32u,key,resource,0u));
    if(!cancel){Ops::Check(resources.Reserve(owner,key)==1u);if(other)Ops::Check(resources.Reserve(owner,key)==2u);}
    const U cmd=o.AllocateVmValue(36u,36u),req=o.AllocateVmValue(12u,12u),data=o.AllocateVmValue(12u,12u);
    o.WriteWord(req,data|1u);o.WriteWord(req+4u,1u);o.WriteWord(req+8u,1u);o.WriteWord(cmd,3u);o.WriteWord(cmd+4u,owner);o.WriteWord(cmd+8u,key);o.WriteByte(cmd+24u,retained?1u:0u);o.WriteWord(cmd+28u,req);
    o.fail_node=oom;
    auto load=[&](U a,U r){Ops::Check(a==owner&&r==req&&o.live.count(data));++o.loads;return fail?0u:resource;};
    const auto result=GuardPublication?CompleteNativeSpecialRequestAndPublish(cmd,o,load):CompleteNativeSpecialRequest(cmd,o,load);
    auto expected=cancel?NativeSpecialCompletion::Cancelled:hit?NativeSpecialCompletion::CacheHit:oom?NativeSpecialCompletion::PublicationAllocationFailed:fail?NativeSpecialCompletion::LoadFailed:NativeSpecialCompletion::Loaded;
    Ops::Check(result==expected&&o.loads==U(!cancel&&!hit&&!oom)&&!o.live.count(req)&&!o.live.count(data)&&!o.lock&&bool(o.live.count(cmd))==retained);
    const bool success=expected==NativeSpecialCompletion::Loaded||expected==NativeSpecialCompletion::CacheHit;
    if(retained){Ops::Check(!o.ReadWord(cmd+28u)&&o.ReadWord(cmd+32u)==(success?resource:0u));o.ReleaseVmValue(cmd,36u,36u);if(!GuardPublication&&expected==NativeSpecialCompletion::Loaded)resources.CallOriginalDisposalResourcePublish(owner,resource,key);}
    const auto pending=FindOriginalDisposalResourceNode(owner+40u,key,o);
    Ops::Check((pending?o.ReadWord(pending+24u):0u)==U(!cancel&&other));
    if(pending)Ops::Check(ConsumeOriginalDisposalRequest(owner,key,o,tree)==1u);
    Ops::Check(o.publishes==U(expected==NativeSpecialCompletion::Loaded));
    if(hit||expected==NativeSpecialCompletion::Loaded){Ops::Check(o.ReadWord(resource+16u)==(hit&&!cancel?2u:1u));if(hit&&!cancel)resources.Release(resource);resources.Release(resource);Ops::Check(o.destroys==1u);}
    Ops::Check(o.live.empty()&&!o.ReadWord(owner+32u)&&!o.ReadWord(owner+40u)&&!o.lock);
  }
}

inline void TestNativeSpecialGuardedPublication(){TestNativeSpecialRequestCompletion<true>();}
