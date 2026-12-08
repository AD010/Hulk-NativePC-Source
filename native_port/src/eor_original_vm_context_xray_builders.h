#pragma once
#include "eor_original_vm_context_range_builders.h"
#include "eor_original_vm_context_chatter_builders.h"
#include "eor_original_vm_script_lookup.h"
#include "eor_original_vm_script_manager.h"
#include "eor_original_vm_script_heap.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 826B46B0. Source table is the original initialized CRC table.
// Identifier normalization differs from attribute-name case folding.
template<class Ops> std::uint32_t HashOriginalScriptMessageName(std::uint32_t text,Ops& ops){
  using U=std::uint32_t;
  U c=ops.ReadByte(text),state=0xffffffffu;
  if(c>=48u&&c<=57u)state=ops.ReadWord(0x82e30ee8u)^0x00ffffffu;
  while(c){
    if(c>=97u&&c<=122u)c-=32u;
    else if(!((c>=65u&&c<=90u)||(c>=48u&&c<=57u)))c=95u;
    state=(state>>8u)^ops.ReadWord(0x82e30c68u+4u*((state&255u)^c));
    c=ops.ReadByte(++text);
  }
  return ~state;
}
// USA 826B2028. The reference count decrements with source-width wrap;
// only an exact zero calls virtual0, not a negative signed count.
template<class Ops> void ReleaseOriginalScriptMessageValue(std::uint32_t p,Ops& ops){
  const auto count=ops.ReadWord(p+4u)-1u;ops.WriteWord(p+4u,count);
  if(!count)ops.CallOriginalScriptValueDestroy(ops.ReadWord(ops.ReadWord(p)),p);
}
// USA 825BAAC8. Prefer the recovered 825B9528 lookup when the backend
// exposes metadata ABI; otherwise preserve its explicit external contract.
// 825EAB90() and 825EA1B8(manager,handler,request) remain game-service
// boundaries. No synthetic success on a miss.
template<class Ops> bool DispatchOriginalScriptMessageRequest(std::uint32_t owner,std::uint32_t request,Ops& ops){
  if(ops.ReadWord(owner+16u)&0x20000000u)return false;
  const auto handler=[&](){
    if constexpr(requires(std::uint32_t a){ops.ReadHalf(a);ops.CallOriginalScriptMetadata(a,a);})
      return ResolveOriginalScriptMessageHandler(owner,request,ops);
    else return ops.ResolveOriginalScriptMessage(owner,request);
  }();
  if(!handler)return false;
  ops.WriteWord(request+20u,owner);
  const auto manager=ops.GetOriginalScriptMessageManager();
  const auto result=ops.ExecuteOriginalScriptMessage(manager,handler,request);
  ReleaseOriginalScriptMessageValue(result,ops);return true;
}
// USA 821B3DF8. Caller supplies 88 disjoint writable source-address bytes
// (original stack+80..167), live for the complete synchronous invocation.
// No host pointer casts. +72/+76 are deliberately untouched. The two
// temporaries are original EAttributeInt objects (821B2890/826B31A0).
template<class Ops,class Dispatch> bool BuildOriginalScriptMessageImpl(std::uint32_t id,std::uint32_t context,std::uint32_t owner,std::uint32_t arg,std::uint32_t scratch,Ops& ops,Dispatch dispatch){
  using U=std::uint32_t;
  for(U offset:{48u,52u,56u,60u,64u,68u,80u,84u})ops.WriteWord(scratch+offset,0u);
  ops.WriteWord(scratch,id);ops.WriteWord(scratch+4u,context);
  U hash=0x811c9dc5u;for(U i=0;i<8u;++i)hash=hash*0x01000193u^ops.ReadByte(scratch+i);
  ops.WriteWord(scratch+60u,2u);
  const auto init=[&](U p,U value){
    ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
    ops.WriteWord(p+12u,value);ops.WriteWord(p,0x82000498u);
    ops.WriteWord(0x82ed29c4u,ops.ReadWord(0x82ed29c4u)+1u);
  };
  init(scratch+32u,hash);init(scratch+16u,arg);
  ops.WriteWord(scratch+64u,owner);ops.WriteWord(scratch+8u,scratch+32u);ops.WriteWord(scratch+52u,0x820005e0u);
  const auto message_id=ops.ReadWord(scratch);ops.WriteWord(scratch+12u,scratch+16u);
  ops.WriteWord(scratch+48u,message_id);ops.WriteWord(scratch+56u,scratch+8u);
  const bool result=dispatch(owner,scratch+48u);
  const auto destroy=[&](U p){ops.WriteWord(p,0x82000498u);ops.WriteWord(0x82ed29c4u,ops.ReadWord(0x82ed29c4u)-1u);ops.WriteWord(p,0x82001288u);};
  destroy(scratch+16u);destroy(scratch+32u);
  ops.ResetContextOwnerSlot(scratch+84u);ops.ResetContextOwnerSlot(scratch+80u);
  return result;
}
template<class Ops> bool BuildOriginalScriptMessage(std::uint32_t id,std::uint32_t context,std::uint32_t owner,std::uint32_t arg,std::uint32_t scratch,Ops& ops){
  return BuildOriginalScriptMessageImpl(id,context,owner,arg,scratch,ops,[&](std::uint32_t p,std::uint32_t r){return DispatchOriginalScriptMessageRequest(p,r,ops);});
}
// Explicit native path. execution_frame is 18 writable source bytes,
// disjoint from the 88-byte request scratch and all live nested frames.
// Both must stay live until synchronous completion. The original successful
// allocator/factory/owner-stack preconditions of ExecuteOriginalScriptHandler
// apply. No opaque manager/lookup callbacks are needed by this path.
template<class Ops> bool BuildOriginalScriptMessageWithManager(std::uint32_t id,std::uint32_t context,std::uint32_t owner,std::uint32_t arg,std::uint32_t scratch,std::uint32_t execution_frame,Ops& ops){
  return BuildOriginalScriptMessageImpl(id,context,owner,arg,scratch,ops,[&](std::uint32_t p,std::uint32_t r){
    if(ops.ReadWord(p+16u)&0x20000000u)return false;
    const auto handler=ResolveOriginalScriptMessageHandler(p,r,ops);if(!handler)return false;
    ops.WriteWord(r+20u,p);
    const auto manager=AcquireOriginalScriptManager(ops);
    const auto result=ExecuteOriginalScriptHandler(manager,handler,r,execution_frame,ops);
    ReleaseOriginalScriptResultNative(result,ops);return true;
  });
}
// Explicit entry point for a caller that already owns the initialized
// OriginalVmValueHeap. The same adapter is passed to nested services;
// this does not install a live game hook or create another allocator.
template<class Values,class Services> bool BuildOriginalScriptMessageWithValueHeap(std::uint32_t id,std::uint32_t context,std::uint32_t owner,std::uint32_t arg,std::uint32_t scratch,std::uint32_t execution_frame,Values& values,Services& services){
  OriginalVmScriptHeapOps ops(values,services);
  return BuildOriginalScriptMessageWithManager(id,context,owner,arg,scratch,execution_frame,ops);
}
// USA 82497828, 822B3ED8 and 821B4890. Three distinct original event
// names; f29 is independent of integer r29 used for config pointer.
// CallOriginalScriptMessage represents the exact 821B3DF8 ABI. A
// source-address backend can implement it with BuildOriginalScriptMessage.
// Finite binary32 inputs/intermediates, RN-even, no implicit contraction.
template<class Ops> void ChooseOriginalXrayAttack(std::uint32_t owner,Ops& ops){
  using U=std::uint32_t;
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float dy=target.y-f(owner+84u),dz=target.z-f(owner+88u),dx=target.x-f(owner+80u);
  const float distance=std::fma(dx,dx,std::fma(dz,dz,dy*dy));
  const auto config=[&](){return ResolveOriginalContextTable(owner+1568u,ops);};
  float ball=f(config()+120u),burst=f(config()+124u);
  const auto third=config();const auto ball_used=ops.ReadByte(owner+1717u);
  float spikes=f(third+128u);const float zero=f(0x820005a0u);
  if(ball_used)ball=zero;
  const auto radius1=config(),radius2=config();
  const float r1=f(radius1+144u),r2=f(radius2+144u),scale=f(0x82001228u);
  if(distance>(r2*r1)*scale)burst=zero;
  if(ops.ReadByte(owner+1716u))spikes=zero;
  const auto random=NextOriginalContextChatterRandom(ops);
  const float fraction=static_cast<float>(random)*f(0x8204aa44u);
  const float choice=fraction*((spikes+burst)+ball);
  const U name=choice<ball?0x82042af8u:choice<burst+ball?0x82042ad8u:0x82042ab8u;
  // The context read precedes hashing (original 822B3ED8).
  const auto context=ops.ReadWord(owner+244u),id=HashOriginalScriptMessageName(name,ops);
  (void)ops.CallOriginalScriptMessage(id,context,owner,0u);
  if(name==0x82042af8u){ops.WriteByte(owner+1717u,1u);ops.WriteByte(owner+1716u,0u);}
  else if(name==0x82042ab8u){ops.WriteByte(owner+1716u,1u);ops.WriteByte(owner+1717u,0u);}
}
template<class Ops> bool TryBuildOriginalContextXray(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x8249aca8u&&method!=0x8218dc00u)return false;
  if constexpr(requires(U a){ops.ReadHalf(a);ops.WriteWord(a,a);ops.CallOriginalScriptMessage(a,a,a,a);}){
    ChooseOriginalXrayAttack(ops.ReadWord(frame+12u),ops);return true;
  }else return false;
}
} // namespace hulk::eor::source_fields
