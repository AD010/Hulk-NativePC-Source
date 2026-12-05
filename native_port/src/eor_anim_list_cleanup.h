#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 826C3A30. The list field contains the last node (the anchor).
// Start with anchor+4, follow links, release the anchor last if reached.
// A null successor terminates the original walk; an isolated anchor
// with null successor is NOT released by the original. Valid ownership
// and non-anchor cycles are the caller's responsibility.
// Ops: Next(token) and ReleaseBlock(token,12,12). No payload release.
template<class Ops> void ClearOriginalAnimationList(std::uint32_t& anchor,Ops& ops) {
  auto node=anchor?ops.Next(anchor):0u;
  while(node) {
    const auto next=node==anchor?0u:ops.Next(node);
    ops.ReleaseBlock(node,12u,12u);
    node=next;
  }
  anchor=0;
}
} // namespace hulk::eor::shared_anim
