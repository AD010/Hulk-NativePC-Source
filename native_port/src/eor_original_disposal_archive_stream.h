#pragma once
#include "eor_original_disposal_special_load.h"
#include "eor_original_disposal_archive_path.h"

namespace hulk::eor::source_fields {
// USA 826C3910: append copies of the list nodes; payload pointers are not
// cloned. The prior append826C3828 and clear826C3A30 already exist. Distinct
// live lists required; self-append would grow the source traversal forever.
template<class Ops> void AppendOriginalDisposalResourceNodes(std::uint32_t destination,std::uint32_t source,Ops& ops){
  for(auto node=ops.ReadWord(source);node;){const auto next=ops.ReadWord(node+8u),payload=ops.ReadWord(node);QueueOriginalWorldActivation(destination,payload,ops);node=next;}
}
// USA 82671750: copy nodes then destroy only the source nodes, not payloads.
template<class Ops> void MergeOriginalDisposalResource(std::uint32_t destination,std::uint32_t source,Ops& ops){
  AppendOriginalDisposalResourceNodes(destination+20u,source+20u,ops);
  ClearOriginalEmitterQueue(source+20u,ops);
}
// USA 825B6828. scratch is the source-width temporary stream pointer.
// Closing occurs under the owner lock; the source slot is cleared before
// callback and cleared again afterwards. File-system lookup remains explicit.
template<class Ops,class FileSystem> void CloseOriginalDisposalArchiveWithServices(std::uint32_t owner,std::uint32_t index,std::uint32_t scratch,Ops& ops,FileSystem& filesystem){
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  if(const auto archive=FindOriginalDisposalArchiveByIndex(owner,index,ops)){
    const auto stream=ops.ReadWord(archive+32u);ops.WriteWord(scratch,stream);ops.WriteWord(archive+32u,0u);
    if(stream){const auto fs=filesystem.CallOriginalDisposalFileSystem();filesystem.CallOriginalDisposalCloseStream(ops.ReadWord(ops.ReadWord(fs)+8u),fs,scratch);}
    ops.WriteWord(archive+32u,0u);ops.WriteWord(archive+16u,0xffffffffu);
  }
  ops.UnlockOriginalDisposalTicket(owner+4u);
}
template<class Ops> void CloseOriginalDisposalArchive(std::uint32_t owner,std::uint32_t index,std::uint32_t scratch,Ops& ops){
  CloseOriginalDisposalArchiveWithServices(owner,index,scratch,ops,ops);
}
// USA 825B6A20. Same-mode cached streams are retained. A mode change closes
// and reconfigures, then opens. Reconfiguration825B6710 is still an explicit
// service. Open virtual4 receives the original nine arguments, including
// the final stack argument. The original retries indefinitely until a stream
// exists: caller must supply a progressing real filesystem/recovery service.
// Archive topology must be externally serialized across unlock/reconfigure.
template<class Ops,class Reconfigure,class FileSystem,class Retry> bool OpenOriginalDisposalArchiveWithRetry(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,Ops& ops,Reconfigure reconfigure,FileSystem& filesystem,Retry retry){
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  const auto archive=FindOriginalDisposalArchiveByIndex(owner,index,ops);
  // Original exits with the lock held on a missing archive. Preserve
  // valid-index behavior, but release on this invalid native request.
  if(!archive){ops.UnlockOriginalDisposalTicket(owner+4u);return false;}
  auto stream=ops.ReadWord(archive+32u);ops.UnlockOriginalDisposalTicket(owner+4u);
  const auto previous_mode=ops.ReadWord(archive+16u);ops.WriteWord(archive+20u,mode);
  if(mode!=previous_mode){CloseOriginalDisposalArchiveWithServices(owner,index,close_scratch,ops,filesystem);stream=0u;ops.WriteWord(archive+32u,0u);reconfigure(archive,ops.ReadWord(owner+48u));}
  if(stream)return true;
  do{
    ops.WriteWord(0x82ed362cu,ops.ReadWord(owner+72u));
    const auto fs=filesystem.CallOriginalDisposalFileSystem();
    const auto mode68=ops.ReadByte(owner+68u),mode61=ops.ReadByte(owner+61u),mode62=ops.ReadByte(owner+62u);
    const auto flags=ops.ReadWord(archive+24u),path=ops.ReadWord(archive+8u);
    filesystem.CallOriginalDisposalOpenStream(ops.ReadWord(ops.ReadWord(fs)+4u),fs,archive+32u,path,0x82002dd0u,mode62?1u:0u,flags,mode61?1u:0u,8u,mode68?2u:1u);
    ops.WriteWord(0x82ed362cu,0u);
    if(ops.ReadWord(archive+32u))break;
    if(!retry())return false;
  }while(!ops.ReadWord(archive+32u));
  return true;
}
// Default wrapper retains original unlimited retry and manager callback.
template<class Ops,class Reconfigure,class FileSystem> bool OpenOriginalDisposalArchiveWithServices(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,Ops& ops,Reconfigure reconfigure,FileSystem& filesystem){
  return OpenOriginalDisposalArchiveWithRetry(owner,index,mode,close_scratch,ops,reconfigure,filesystem,[&](){const auto manager=ops.ReadWord(0x82e72ddcu);ops.CallOriginalDisposalOpenRetry(ops.ReadWord(ops.ReadWord(manager)+92u),manager);return true;});
}
template<class Ops,class Reconfigure> bool OpenOriginalDisposalArchiveWithReconfigure(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,Ops& ops,Reconfigure reconfigure){
  return OpenOriginalDisposalArchiveWithServices(owner,index,mode,close_scratch,ops,reconfigure,ops);
}
template<class Ops> void OpenOriginalDisposalArchive(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,Ops& ops){
  (void)OpenOriginalDisposalArchiveWithReconfigure(owner,index,mode,close_scratch,ops,[&](auto a,auto b){ops.CallOriginalDisposalArchiveReconfigure(a,b);});
}
// Host admission: reject unsupported signed decimal suffix before any
// stream/lock mutation. Scratch is producer-local; archive fields and base
// path must remain stable until open finishes, and allocations must succeed.
template<class Ops> bool OpenOriginalDisposalArchiveWithPath(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,std::uint32_t path_scratch,Ops& ops){
  if(!OriginalArchiveModeFits(mode))return false;
  return OpenOriginalDisposalArchiveWithReconfigure(owner,index,mode,close_scratch,ops,[&](auto a,auto b){(void)ReconfigureOriginalDisposalArchive(a,b,path_scratch,ops);});
}
// Complete special archive path with recovered stream opening and list merge.
// close_scratch is producer-local; load_scratch belongs to the worker.
template<class Ops,class Queue> std::uint32_t InvokeOriginalDisposalLoadWithStreams(std::uint32_t service,std::uint32_t owner,std::uint32_t key,std::uint32_t request,std::uint32_t prepare,std::uint32_t count,std::uint32_t blocking,std::uint32_t close_scratch,Ops& ops,Queue enqueue){
  return InvokeOriginalDisposalLoadWithPreparation(service,owner,key,request,prepare,count,blocking,ops,enqueue,[&](auto,auto o,auto c){PrepareOriginalSpecialDisposalRequestWithOpen(o,c,ops,[&](auto p,auto i,auto m){OpenOriginalDisposalArchive(p,i,m,close_scratch,ops);});});
}
template<class Ops> void LoadOriginalDisposalResourceCommandWithStreams(std::uint32_t cmd,std::uint32_t load_scratch,Ops& ops){
  OriginalDisposalResourceServices<Ops> resources(ops);
  LoadOriginalDisposalResourceCommandWithSpecial(cmd,ops,resources,[&](auto owner,auto request){return LoadOriginalSpecialDisposalResourceWithMerge(owner,request,load_scratch,ops,[&](auto a,auto b){MergeOriginalDisposalResource(a,b,ops);});});
}
} // namespace hulk::eor::source_fields
