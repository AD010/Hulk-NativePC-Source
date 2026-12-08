#pragma once
#include <cstdint>
#include <bit>
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 826C3828. The list word holds the tail; tail+4 is the head.
// Nodes are 12 source bytes: value, next, previous. Head.prev is zero.
template<class Ops> void PrependOriginalScriptFrame(std::uint32_t list,std::uint32_t frame,Ops& ops){
  const auto p=ops.AllocateVmValue(12u,12u);if(!p)return;
  ops.WriteWord(p,frame);ops.WriteWord(p+8u,0u);
  if(const auto tail=ops.ReadWord(list)){
    const auto head=ops.ReadWord(tail+4u);ops.WriteWord(tail+4u,p);ops.WriteWord(p+4u,head);ops.WriteWord(head+8u,p);
  }else{ops.WriteWord(p+4u,p);ops.WriteWord(list,p);}
}
// USA 826C3760. Requires a live node belonging to this list.
template<class Ops> void RemoveOriginalScriptFrame(std::uint32_t list,std::uint32_t node,Ops& ops){
  const auto prev=ops.ReadWord(node+8u),next=ops.ReadWord(node+4u);
  if(prev)ops.WriteWord(prev+4u,next);else ops.WriteWord(ops.ReadWord(list)+4u,next);
  if(ops.ReadWord(list)==node)ops.WriteWord(list,prev);else ops.WriteWord(next+8u,prev);
  ops.ReleaseVmValue(node,12u,12u);
}
// USA 825EC850. Pop the active frame and restore current from the new
// head only when depth remains nonzero. Valid list/depth invariant.
template<class Ops> void PopOriginalScriptFrame(std::uint32_t manager,Ops& ops){
  if(!ops.ReadWord(manager+11448u))return;
  const auto list=manager+11444u,tail=ops.ReadWord(list);
  RemoveOriginalScriptFrame(list,tail?ops.ReadWord(tail+4u):0u,ops);
  const auto depth=ops.ReadWord(manager+11448u)-1u;ops.WriteWord(manager+11448u,depth);
  std::uint32_t current=0u;
  if(depth){const auto last=ops.ReadWord(list);current=ops.ReadWord(last?ops.ReadWord(last+4u):0u);}
  ops.WriteWord(manager,current);
}
// USA 825EA070 / 825EA1B8. Caller provides 18 disjoint writable source
// bytes corresponding to stack+80..97. Bytes +12..15 are untouched.
// Live handlers, nonnull result/factory, valid owner stack and successful
// node allocation are original preconditions. Backend handler is synchronous
// and must balance nested frames. This is frame dispatch, not script execution.
template<class Ops> std::uint32_t ExecuteOriginalScriptHandler(std::uint32_t manager,std::uint32_t handler,std::uint32_t request,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  const auto tag=ops.ReadByte(handler+8u)&255u;
  if(tag==122u){
    const auto result=ops.ReadWord(manager+11460u);ops.WriteWord(frame+4u,result);ops.WriteWord(result+4u,ops.ReadWord(result+4u)+1u);
  }else{
    const auto index=static_cast<U>(tag>=128u?tag-256u:tag);
    const auto desc=ops.ReadWord(0x82ed2038u+4u*index);
    ops.WriteWord(frame+4u,ops.CreateOriginalScriptResult(ops.ReadWord(desc)));
  }
  const auto payload=ops.ReadWord(handler+4u);
  ops.WriteWord(frame,request);ops.WriteWord(frame+8u,payload);ops.WriteByte(frame+16u,0u);ops.WriteByte(frame+17u,0u);
  PrependOriginalScriptFrame(manager+11444u,frame,ops);
  const auto old_owner_depth=ops.ReadWord(manager+32u),old_depth=ops.ReadWord(manager+11448u);
  ops.WriteWord(manager,frame);ops.WriteWord(manager+11448u,old_depth+1u);
  const auto owner=ops.ReadWord(request+20u);
  if(ops.ReadWord(manager+4u*(old_owner_depth+2093u))!=owner){
    const auto depth=old_owner_depth+1u;ops.WriteWord(manager+32u,depth);ops.WriteWord(manager+4u*(depth+2093u),owner);
  }
  if(!(ops.ReadWord(ops.ReadWord(request+20u)+16u)&0x00040000u))ops.InvokeOriginalScriptHandler(ops.ReadWord(handler),manager);
  PopOriginalScriptFrame(manager,ops);
  for(;;){
    const auto depth=ops.ReadWord(manager+32u);
    if(std::bit_cast<std::int32_t>(depth)<=std::bit_cast<std::int32_t>(old_owner_depth))break;
    ops.WriteWord(manager+4u*(ops.ReadWord(manager+32u)+2093u),0u);
    ops.WriteWord(manager+32u,ops.ReadWord(manager+32u)-1u);
  }
  if(!ops.ReadWord(manager+11448u)&&ops.ReadByte(manager+5u))ops.WriteByte(manager+5u,0u);
  return ops.ReadWord(frame+4u);
}
// USA 826B3AF0, the original cached EAttributeVoid constructor.
template<class Ops> void InitializeOriginalScriptVoid(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x82072630u);ops.WriteWord(0x82ed2a2cu,ops.ReadWord(0x82ed2a2cu)+1u);
}
// USA 826B3DA8. Single-threaded original initialization protocol.
// Exit registration is an explicit CRT boundary with the source callback.
template<class Ops> std::uint32_t AcquireOriginalScriptVoid(Ops& ops){
  if(const auto p=ops.ReadWord(0x82ed2a30u))return p;
  const auto flags=ops.ReadWord(0x82ed2a48u);ops.WriteByte(0x82ed2a44u,1u);
  constexpr std::uint32_t p=0x82ed2a38u;
  if(!(flags&1u)){ops.WriteWord(0x82ed2a48u,flags|1u);InitializeOriginalScriptVoid(p,ops);ops.RegisterOriginalScriptExit(0x82cc0720u);}
  ops.WriteWord(0x82ed2a30u,p);return p;
}
// USA 825EA6D0. Do not clear the entire object: only original writes.
// ResetContextOwnerSlot is the existing owner registry ABI.
template<class Ops> void InitializeOriginalScriptManager(std::uint32_t p,Ops& ops){
  using U=std::uint32_t;
  for(U offset:{11444u,11456u,11484u,11492u,11488u,0u})ops.WriteWord(p+offset,0u);
  ops.WriteByte(p+4u,0u);
  for(U offset:{24u,28u,40u})ops.WriteWord(p+offset,0u);
  ops.WriteByte(p+5u,0u);
  for(U offset:{11448u,32u,36u,11452u,48u,44u})ops.WriteWord(p+offset,0u);
  ops.WriteWord(p+11460u,AcquireOriginalScriptVoid(ops));ops.ResetContextOwnerSlot(p+11456u);
  const auto offset=ops.ReadWord(p+24u);ops.WriteWord(p+11464u,0u);
  const auto initial=ops.ReadWord(0x820005d0u);ops.WriteByte(p+offset+6u,0u);ops.WriteWord(p+11468u,initial);
  ops.WriteWord(p+11480u,ops.ReadWord(0x820005a0u));ops.WriteWord(p+11472u,0u);ops.WriteWord(p+11476u,0xffffffffu);
}
// USA 825EAB90. Repeated calls return the original published singleton.
// Initialization flag is set before constructor/exit registration.
template<class Ops> std::uint32_t AcquireOriginalScriptManager(Ops& ops){
  if(const auto p=ops.ReadWord(0x82e68628u))return p;
  const auto flags=ops.ReadWord(0x82e6b31cu);ops.WriteByte(0x82e6b318u,1u);
  constexpr std::uint32_t p=0x82e68630u;
  if(!(flags&1u)){ops.WriteWord(0x82e6b31cu,flags|1u);InitializeOriginalScriptManager(p,ops);ops.RegisterOriginalScriptExit(0x82cc02a8u);}
  ops.WriteWord(0x82e68628u,p);return p;
}
} // namespace hulk::eor::source_fields
