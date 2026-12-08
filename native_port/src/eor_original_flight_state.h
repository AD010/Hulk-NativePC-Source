#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 822B3AF0 (8213FBA0). The first component is optional; the
// original checks its derived +112 pointer before writing byte +138.
// The second component receives the full original r4 through virtual68.
// This is the shared physics toggle, not the class-specific transition.
template<class Ops> void SetOriginalFlightPhysicsState(std::uint32_t owner,std::uint32_t enabled,Ops& ops){
  if(const auto p=ops.ReadWord(owner+324u);p&&p+112u)ops.WriteByte(p+138u,enabled&255u);
  if(const auto p=ops.ReadWord(owner+332u))ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(p)+68u),p,enabled);
}
// USA 822E0DC0 (82145360). The handle's +4 pointer is the sole predicate.
template<class Ops> bool HasOriginalFlightHandle(std::uint32_t handle,Ops& ops){return ops.ReadWord(handle+4u)!=0u;}
} // namespace hulk::eor::source_fields
