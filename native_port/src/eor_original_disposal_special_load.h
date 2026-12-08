#pragma once
#include "eor_original_disposal_load_producer.h"

namespace hulk::eor::source_fields {
// USA 8260F0B8 (12-byte entries) and 825E73F0 (4-byte entries).
// The low bit distinguishes a direct address from an indirect descriptor.
// Valid nonnegative counts, nonoverlapping allocations and source-width
// addresses are required. Allocation failure leaves the old array unchanged.
template<class Ops> std::uint32_t OriginalDisposalArrayData(std::uint32_t descriptor,Ops& ops){
  return descriptor&1u?descriptor&~1u:ops.ReadWord(descriptor);
}
template<unsigned Words,class Ops> void ResizeOriginalDisposalArray(std::uint32_t array,std::uint32_t count,std::uint32_t capacity,Ops& ops){
  static_assert(Words==1u||Words==3u);
  if(!capacity)capacity=count;
  if(!capacity){ops.CallOriginalDisposalDescriptorRelease(ops.ReadWord(array));ops.WriteWord(array,0u);ops.WriteWord(array+8u,0u);ops.WriteWord(array+4u,0u);return;}
  if(ops.ReadWord(array+8u)!=capacity){
    const auto replacement=ops.CallOriginalDisposalDescriptorAllocate(0u,0u,capacity*4u*Words,4u);
    if(!replacement)return;
    if(const auto old=ops.ReadWord(array)){
      const auto previous=ops.ReadWord(array+4u),copy=count<previous?count:previous;
      const auto src=OriginalDisposalArrayData(old,ops),dst=OriginalDisposalArrayData(replacement,ops);
      for(std::uint32_t i=0;i<copy*Words;++i)ops.WriteWord(dst+4u*i,ops.ReadWord(src+4u*i));
      ops.CallOriginalDisposalDescriptorRelease(ops.ReadWord(array));
    }
    ops.WriteWord(array,replacement);ops.WriteWord(array+8u,capacity);
  }
  ops.WriteWord(array+4u,count);
}
// USA 826B1770 and 825B66A0. The manager list uses the forward
// link at +16 and the first node's +12 holds the tail.
template<class Ops> std::uint32_t CountOriginalDisposalArchiveNodes(std::uint32_t tree,Ops& ops){
  std::uint32_t count=0;
  for(auto node=ops.ReadWord(tree);node;node=ops.ReadWord(node+16u))++count;
  return count;
}
template<class Ops> std::uint32_t FindOriginalDisposalArchiveByIndex(std::uint32_t owner,std::uint32_t index,Ops& ops){
  const auto list=owner+52u,count=CountOriginalDisposalArchiveNodes(list,ops);
  if(index>=count)return 0u;
  std::uint32_t result=0u,i=0u;
  for(auto node=ops.ReadWord(list);node&&i<count;node=ops.ReadWord(node+16u),++i)if(i==index)result=ops.ReadWord(node+24u);
  return result;
}
// USA 8260E0D0: two reverse traversals of the same live archive list.
// Each matching key contributes one 12-byte request: archive stream, offset,
// and length/parameter. The third metadata word is passed to 825B6A20.
// Caller must serialize archive topology and ensure allocation success before
// invoking this exact path; original dereferences a failed request allocation.
// Archive opening is a distinct synchronous service, not a fake stream.
template<class Ops,class Open> void PrepareOriginalSpecialDisposalRequestWithOpen(std::uint32_t owner,std::uint32_t cmd,Ops& ops,Open open){
  if(!cmd||owner!=0x82e68584u)return;
  const auto list=owner+52u,key=ops.ReadWord(cmd+8u);
  const auto head=ops.ReadWord(list);
  std::uint32_t count=0;
  for(auto node=head?ops.ReadWord(head+12u):0u;node;){
    const auto first=ops.ReadWord(list),archive=ops.ReadWord(node+24u),table=ops.ReadWord(archive+28u);
    if(table&&FindOriginalDisposalSortedKey(key,table+4u,ops.ReadWord(table),ops)!=0xffffffffu)++count;
    if(node==first)break;
    node=ops.ReadWord(node+12u);
  }
  const auto request=ops.AllocateVmValue(12u,12u);
  if(request){ops.WriteWord(request,0u);ops.WriteWord(request+8u,0u);ops.WriteWord(request+4u,0u);}
  ResizeOriginalDisposalArray<3>(request,count,0u,ops);
  auto index=CountOriginalDisposalArchiveNodes(list,ops)-1u;
  const auto first=ops.ReadWord(list);
  std::uint32_t offset=0u;
  for(auto node=first?ops.ReadWord(first+12u):0u;node;--index){
    const auto archive=ops.ReadWord(node+24u),table=ops.ReadWord(archive+28u);
    if(table){const auto n=ops.ReadWord(table),found=FindOriginalDisposalSortedKey(key,table+4u,n,ops);
      if(found!=0xffffffffu){
        const auto metadata=table+4u*(3u*found+n+1u);
        const auto a=ops.ReadWord(metadata),b=ops.ReadWord(metadata+4u),c=ops.ReadWord(metadata+8u);
        open(owner,index,c);
        const auto dst=OriginalDisposalArrayData(ops.ReadWord(request),ops)+offset;
        ops.WriteWord(dst,ops.ReadWord(archive+32u));ops.WriteWord(dst+4u,a);ops.WriteWord(dst+8u,b);offset+=12u;
      }
    }
    if(node==ops.ReadWord(list))break;
    node=ops.ReadWord(node+12u);
  }
  ops.WriteWord(cmd+28u,request);
}
template<class Ops> void PrepareOriginalSpecialDisposalRequest(std::uint32_t owner,std::uint32_t cmd,Ops& ops){
  PrepareOriginalSpecialDisposalRequestWithOpen(owner,cmd,ops,[&](auto o,auto i,auto c){ops.CallOriginalDisposalOpenArchive(o,i,c);});
}
// USA 825E72F0. Erase contiguous words, retaining allocation and trailing
// storage. Valid index/count within array's live count required.
template<class Ops> void EraseOriginalDisposalArrayWords(std::uint32_t array,std::uint32_t index,std::uint32_t count,Ops& ops){
  const auto descriptor=ops.ReadWord(array),data=descriptor?OriginalDisposalArrayData(descriptor,ops):0u;
  const auto n=ops.ReadWord(array+4u);
  for(auto i=index+count;i<n;++i)ops.WriteWord(data+4u*(i-count),ops.ReadWord(data+4u*i));
  ops.WriteWord(array+4u,ops.ReadWord(array+4u)-count);
}
// USA 825E7060. scratch is exclusive 12-byte source array storage,
// corresponding to the original private stack. Every load must yield a valid
// resource; original merge dereferences the secondary result unconditionally.
// Preserve the first resource, merge and delete the others in order. The
// actual merge82671750 and class-specific virtual24 are explicit services.
template<class Ops,class Merge> std::uint32_t LoadOriginalSpecialDisposalResourceWithMerge(std::uint32_t owner,std::uint32_t request,std::uint32_t scratch,Ops& ops,Merge merge){
  const auto count=ops.ReadWord(request+4u);if(!count||(count&0x80000000u))return 0u;
  ops.WriteWord(scratch,0u);ops.WriteWord(scratch+8u,0u);ops.WriteWord(scratch+4u,0u);
  ResizeOriginalDisposalArray<1>(scratch,count,0u,ops);
  const auto descriptor=ops.ReadWord(scratch);
  for(std::uint32_t i=0;i<count;++i){
    const auto entry=OriginalDisposalArrayData(ops.ReadWord(request),ops)+12u*i;
    const auto object=ops.ReadWord(entry),parameter=ops.ReadWord(entry+4u);
    ops.CallOriginalDisposalPrepare(ops.ReadWord(ops.ReadWord(object)+12u),object,parameter,0u);
    const auto dst=OriginalDisposalArrayData(descriptor,ops);
    const auto value=ops.ReadWord(entry+8u),current=ops.ReadWord(entry);
    ops.WriteWord(dst+4u*i,LoadOriginalDisposalResource(owner,current,value,ops));
  }
  const auto result=ops.ReadWord(OriginalDisposalArrayData(descriptor,ops));
  EraseOriginalDisposalArrayWords(scratch,0u,1u,ops);
  const auto remaining=ops.ReadWord(scratch+4u),rest=ops.ReadWord(scratch);
  for(std::uint32_t i=0;i<remaining;++i){
    const auto resource=ops.ReadWord(OriginalDisposalArrayData(rest,ops)+4u*i);
    merge(result,resource);
    if(resource)ops.CallOriginalDisposalDeleteResource(ops.ReadWord(ops.ReadWord(resource)+24u),resource,1u);
    ops.WriteWord(OriginalDisposalArrayData(rest,ops)+4u*i,0u);
  }
  ops.CallOriginalDisposalDescriptorRelease(rest);return result;
}
template<class Ops> std::uint32_t LoadOriginalSpecialDisposalResource(std::uint32_t owner,std::uint32_t request,std::uint32_t scratch,Ops& ops){
  return LoadOriginalSpecialDisposalResourceWithMerge(owner,request,scratch,ops,[&](auto a,auto b){ops.CallOriginalDisposalMergeResource(a,b);});
}
// Use the recovered special preparation/loader in the existing command
// producer and resource ownership implementation. Scratch storage belongs
// to the active worker; it must not overlap requests or the barrier.
template<class Ops,class Queue> std::uint32_t InvokeOriginalDisposalLoadWithArchives(std::uint32_t service,std::uint32_t owner,std::uint32_t key,std::uint32_t request,std::uint32_t prepare,std::uint32_t count,std::uint32_t blocking,Ops& ops,Queue enqueue){
  return InvokeOriginalDisposalLoadWithPreparation(service,owner,key,request,prepare,count,blocking,ops,enqueue,[&](auto,auto o,auto c){PrepareOriginalSpecialDisposalRequest(o,c,ops);});
}
template<class Ops> void LoadOriginalDisposalResourceCommandWithArchives(std::uint32_t cmd,std::uint32_t scratch,Ops& ops){
  OriginalDisposalResourceServices<Ops> resources(ops);
  LoadOriginalDisposalResourceCommandWithSpecial(cmd,ops,resources,[&](auto owner,auto request){return LoadOriginalSpecialDisposalResource(owner,request,scratch,ops);});
}
} // namespace hulk::eor::source_fields
