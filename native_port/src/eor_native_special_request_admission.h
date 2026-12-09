#pragma once
#include "eor_original_filesystem_native_binding.h"
#include <limits>

namespace hulk::eor::source_fields {
// Native admission policy for the recovered 8260E0D0/8260E2A0 path.
// Caller owns one pending reservation, and serializes archive topology,
// mode changes and stream lifetime until the worker consumes the request.
// Earlier successfully opened archives remain cached on failure (owner-owned).
// This does not install a guest hook or implement class-specific load virtuals.
enum class NativeSpecialAdmission { Queued, Invalid, NoMatch, AllocationFailed, OpenFailed, QueueRejected };
struct NativeSpecialSubmission {
  NativeSpecialAdmission status;
  std::uint32_t retained_command; // nonzero only for accepted blocking commands
};
// Return success only with an entirely populated request. The callback must
// return a bool and leave a live source stream at archive+32 on success.
// Source tables/links must be valid and stable, and callbacks nonthrowing.
template<class Ops,class Open> NativeSpecialAdmission PrepareNativeSpecialRequest(std::uint32_t owner,std::uint32_t key,std::uint32_t& request,Ops& ops,Open open){
  using U=std::uint32_t;
  request=0u;
  if(owner!=0x82e68584u)return NativeSpecialAdmission::Invalid;
  const auto list=owner+52u,head=ops.ReadWord(list);
  U count=0u;
  for(auto node=head?ops.ReadWord(head+12u):0u;node;){
    const auto archive=ops.ReadWord(node+24u),table=ops.ReadWord(archive+28u);
    if(table&&FindOriginalDisposalSortedKey(key,table+4u,ops.ReadWord(table),ops)!=0xffffffffu){
      if(count==0x7fffffffu/12u)return NativeSpecialAdmission::Invalid;
      ++count;
    }
    if(node==head)break;
    node=ops.ReadWord(node+12u);
  }
  if(!count)return NativeSpecialAdmission::NoMatch;
  auto r=ops.AllocateVmValue(12u,12u);
  if(!r)return NativeSpecialAdmission::AllocationFailed;
  auto d=ops.CallOriginalDisposalDescriptorAllocate(0u,0u,count*12u,4u);
  if(!d){ops.ReleaseVmValue(r,12u,12u);return NativeSpecialAdmission::AllocationFailed;}
  ops.WriteWord(r,d);ops.WriteWord(r+4u,count);ops.WriteWord(r+8u,count);
  auto fail=[&](NativeSpecialAdmission status){DeleteOriginalDisposalResourceRequest(r,ops);return status;};
  U index=CountOriginalDisposalArchiveNodes(list,ops)-1u,offset=0u;
  for(auto node=ops.ReadWord(head+12u);node;--index){
    const auto archive=ops.ReadWord(node+24u),table=ops.ReadWord(archive+28u);
    if(table){const auto n=ops.ReadWord(table),found=FindOriginalDisposalSortedKey(key,table+4u,n,ops);
      if(found!=0xffffffffu){
        const auto metadata=table+4u*(3u*found+n+1u);
        const auto a=ops.ReadWord(metadata),b=ops.ReadWord(metadata+4u),mode=ops.ReadWord(metadata+8u);
        if(!open(owner,index,mode)||!ops.ReadWord(archive+32u))return fail(NativeSpecialAdmission::OpenFailed);
        // Resolve after opening: it may allocate/relocate a managed block.
        const auto data=OriginalDisposalArrayData(d,ops);
        if(!data||offset>=count*12u||data>0xffffffffu-offset-11u)return fail(NativeSpecialAdmission::Invalid);
        ops.WriteWord(data+offset,ops.ReadWord(archive+32u));ops.WriteWord(data+offset+4u,a);ops.WriteWord(data+offset+8u,b);offset+=12u;
      }
    }
    if(node==head)break;
    node=ops.ReadWord(node+12u);
  }
  if(offset!=count*12u)return fail(NativeSpecialAdmission::Invalid);
  request=r;return NativeSpecialAdmission::Queued;
}
// Only queue admission, not barrier or actual load. Enqueue must return true
// iff it took ownership. For a retained command the caller must wait for the
// real FIFO barrier before reading/releasing it. A failed admission consumes
// exactly the caller's one pending reservation, not other callers' requests.
template<class Ops,class Open,class Queue> NativeSpecialSubmission SubmitNativeSpecialRequest(std::uint32_t service,std::uint32_t owner,std::uint32_t key,std::uint32_t prepare,std::uint32_t count,std::uint32_t blocking,Ops& ops,Open open,Queue enqueue){
  if(owner!=0x82e68584u)return {NativeSpecialAdmission::Invalid,0u};
  OriginalOwnerRegistryStorage<Ops> tree(ops);
  auto fail=[&](NativeSpecialAdmission s){(void)ConsumeOriginalDisposalRequest(owner,key,ops,tree);return NativeSpecialSubmission{s,0u};};
  if(IsOriginalDisposalWorkerThread(service,ops))return fail(NativeSpecialAdmission::Invalid);
  const auto cmd=ops.AllocateVmValue(36u,36u);
  if(!cmd)return fail(NativeSpecialAdmission::AllocationFailed);
  std::uint32_t request=0u;
  const auto prepared=PrepareNativeSpecialRequest(owner,key,request,ops,open);
  if(prepared!=NativeSpecialAdmission::Queued){ops.ReleaseVmValue(cmd,36u,36u);return fail(prepared);}
  ops.WriteWord(cmd,3u);ops.WriteWord(cmd+4u,owner);ops.WriteWord(cmd+8u,key);ops.WriteWord(cmd+12u,0xffffffffu);
  ops.WriteWord(cmd+16u,prepare);ops.WriteWord(cmd+20u,count);ops.WriteByte(cmd+24u,blocking&255u);ops.WriteWord(cmd+28u,request);ops.WriteWord(cmd+32u,0u);
  if(!enqueue(service+3212u,cmd,1u)){DeleteOriginalDisposalResourceRequest(request,ops);ops.ReleaseVmValue(cmd,36u,36u);return fail(NativeSpecialAdmission::QueueRejected);}
  return {NativeSpecialAdmission::Queued,(blocking&255u)?cmd:0u};
}
// Native worker completion for commands admitted by SubmitNativeSpecialRequest.
// The loader callback owns any partial resource construction on failure and
// returns zero only after retiring those partial resources. No real resource
// virtual is replaced here. Retained command ownership remains with producer.
enum class NativeSpecialCompletion { Loaded, CacheHit, Cancelled, LoadFailed, PublicationAllocationFailed };
template<class Ops,class Load> NativeSpecialCompletion CompleteNativeSpecialRequest(std::uint32_t cmd,Ops& ops,Load load){
  const auto owner=ops.ReadWord(cmd+4u),key=ops.ReadWord(cmd+8u),request=ops.ReadWord(cmd+28u);
  const bool retained=ops.ReadByte(cmd+24u)!=0u;
  OriginalDisposalResourceServices<Ops> services(ops);
  OriginalOwnerRegistryStorage<Ops> tree(ops);
  const auto lookup=services.CallOriginalDisposalResourceLookup(owner,key);
  auto outcome=NativeSpecialCompletion::Cancelled;
  std::uint32_t result=0u;
  if(lookup.existing_count){
    if(lookup.resource){result=lookup.resource;outcome=NativeSpecialCompletion::CacheHit;}
    else{
      result=load(owner,request);
      outcome=result?NativeSpecialCompletion::Loaded:NativeSpecialCompletion::LoadFailed;
      if(!result)(void)ConsumeOriginalDisposalRequest(owner,key,ops,tree);
    }
  }
  // The prepared request belongs to this command on every completion path,
  // including hits and cancellation. Streams themselves remain owner-owned.
  if(request)DeleteOriginalDisposalResourceRequest(request,ops);
  ops.WriteWord(cmd+28u,0u);ops.WriteWord(cmd+32u,retained?result:0u);
  if(!retained){
    if(outcome==NativeSpecialCompletion::Loaded)services.CallOriginalDisposalResourcePublish(owner,result,key);
    ops.ReleaseVmValue(cmd,36u,36u);
  }
  return outcome;
}
// Native worker policy: reserve the registry node before invoking the loader.
// The worker gate excludes all concurrent owner mutations and callback
// reentry. A successful loader returns a new live resource with one reference;
// a failing loader has already cleaned up its partial construction.
// Unlike the source publisher, allocation failure cannot leave an unregistered
// resource. Publication precedes completion, including for retained commands.
template<class Ops,class Load> NativeSpecialCompletion CompleteNativeSpecialRequestAndPublish(std::uint32_t cmd,Ops& ops,Load load){
  const auto owner=ops.ReadWord(cmd+4u),key=ops.ReadWord(cmd+8u),request=ops.ReadWord(cmd+28u);
  const bool retained=ops.ReadByte(cmd+24u)!=0u;
  OriginalOwnerRegistryStorage<Ops> tree(ops);
  const auto lookup=LookupOriginalDisposalResource(owner,key,ops,tree);
  auto outcome=NativeSpecialCompletion::Cancelled;
  std::uint32_t result=0u;
  if(lookup.existing_count){
    if(lookup.resource){result=lookup.resource;outcome=NativeSpecialCompletion::CacheHit;}
    else{
      const auto node=ops.AllocateVmValue(28u,28u);
      if(!node)outcome=NativeSpecialCompletion::PublicationAllocationFailed;
      else{
        result=load(owner,request);
        if(result){
          ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
          ops.WriteWord(result+8u,owner);ops.WriteWord(result+12u,key);
          tree.InsertPreparedRegistryEntry(owner+32u,key,result,node);
          ops.UnlockOriginalDisposalTicket(owner+4u);
          ops.CallOriginalResourceLifecycleVirtual(ops.ReadWord(ops.ReadWord(result)+40u),result);
          outcome=NativeSpecialCompletion::Loaded;
        }else{ops.ReleaseVmValue(node,28u,28u);outcome=NativeSpecialCompletion::LoadFailed;}
      }
      // Exactly one pending reservation is retired, also on load/OOM failure.
      (void)ConsumeOriginalDisposalRequest(owner,key,ops,tree);
    }
  }
  if(request)DeleteOriginalDisposalResourceRequest(request,ops);
  ops.WriteWord(cmd+28u,0u);ops.WriteWord(cmd+32u,retained?result:0u);
  if(!retained)ops.ReleaseVmValue(cmd,36u,36u);
  return outcome;
}
} // namespace hulk::eor::source_fields
