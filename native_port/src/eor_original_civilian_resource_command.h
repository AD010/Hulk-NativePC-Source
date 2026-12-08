#pragma once
#include "eor_original_matrix_quaternion.h"
#include "eor_original_world_registration.h"

namespace hulk::eor::source_fields {
// USA 8224FA84..8224FBD0, common tail for zero and nonzero resource IDs.
// Original virtual124 runs even for ID zero. Component gate8212B100,
// clock virtual16 and allocator are explicit services. Command storage
// 52/52 must be allocated successfully, as in the original. Queue-node
// failure leaves the allocated command unchanged (no invented cleanup).
// Matrix, position and command regions must be live; finite binary32.
template<class Ops> void FinishOriginalCivilianResource(std::uint32_t p,std::uint32_t id,Ops& ops){
  using U=std::uint32_t;
  ops.CallOriginalCivilianResourceReady(ops.ReadWord(ops.ReadWord(p)+124u),p);
  if(ops.CallCivilianComponentGate(ops.ReadWord(0x82e680c0u))&255u)return;
  const U cmd=ops.AllocateVmValue(52u,52u);
  if(cmd){
    ops.WriteWord(cmd+8u,0u);ops.WriteWord(cmd+4u,0xffffffffu);ops.WriteWord(cmd,0x820050e0u);
    for(U i=12u;i<52u;i+=4u)ops.WriteWord(cmd+i,0u);
  }
  const auto component=ops.ReadWord(p+212u);
  ops.WriteWord(cmd+16u,id);ops.WriteWord(cmd+4u,component);
  for(U i=0;i<12u;i+=4u)ops.WriteWord(p+1064u+i,ops.ReadWord(p+80u+i));
  for(U i=0;i<12u;i+=4u)ops.WriteWord(p+1036u+i,ops.ReadWord(p+1064u+i));
  OriginalMatrixToQuaternion(p+1076u,p+32u,ops);
  const auto x=ops.ReadWord(p+1076u),y=ops.ReadWord(p+1080u),z=ops.ReadWord(p+1084u),w=ops.ReadWord(p+1088u);
  ops.WriteWord(p+1048u,x);ops.WriteWord(p+1052u,y);ops.WriteWord(p+1056u,z);ops.WriteWord(p+1060u,w);
  for(U i=0;i<12u;i+=4u)ops.WriteWord(cmd+20u+i,ops.ReadWord(p+1036u+i));
  for(U i=0;i<16u;i+=4u)ops.WriteWord(cmd+32u+i,ops.ReadWord(p+1048u+i));
  const auto context=ops.ReadWord(0x82e5aa94u)+32u,clock=ops.ReadWord(0x82e71760u);
  const auto time=ops.CallOriginalCivilianResourceClock(ops.ReadWord(ops.ReadWord(clock)+16u),clock,context);
  ops.WriteWord(cmd+48u,time);
  QueueOriginalWorldActivation(ops.ReadWord(0x82e5aa94u)+4u,cmd,ops);
}
} // namespace hulk::eor::source_fields
