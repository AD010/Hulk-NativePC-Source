#pragma once
#include <cstdint>

namespace hulk::eor::xdk {
// Read-only summary of observed command segments, split at Resolve/Present.
// These are NOT inferred engine pass IDs, GPU timings or proof of submission.
struct ObservedPassSegment {
  uint64_t first=0, last=0, draws=0, clears=0, target_changes=0;
};
struct ObservedPassLedger {
  uint64_t segments=0, draws=0, resolves=0, presents=0, unassigned_draws=0;
  uint64_t focus_matches=0, focus_segment=0;
  ObservedPassSegment focus{};
};
template<class Commands>
ObservedPassLedger SummarizeObservedPasses(const Commands& commands,
                                         uint32_t focus=UINT32_MAX) noexcept {
  ObservedPassLedger out{};
  ObservedPassSegment segment{};
  bool open=false, focused=false;
  uint64_t position=0;
  const auto close=[&]() noexcept {
    if(!open)return;
    if(focused && out.focus_matches==1) {
      out.focus_segment=out.segments;
      out.focus=segment;
    }
    ++out.segments;
    segment={}; open=false; focused=false;
  };
  for(const auto& cmd:commands) {
    using K=decltype(cmd.kind);
    if(!open){segment.first=position;open=true;}
    segment.last=position++;
    switch(cmd.kind) {
      case K::DrawVertices: case K::DrawIndexedVertices:
      case K::DrawVerticesUP: case K::EndVertices:
        ++out.draws; ++segment.draws;
        if(cmd.draw_ordinal==UINT32_MAX)++out.unassigned_draws;
        else if(focus!=UINT32_MAX && cmd.draw_ordinal==focus) {
          ++out.focus_matches; focused=true;
        }
        break;
      case K::ClearF: ++segment.clears; break;
      case K::SetRenderTarget: case K::SetDepthStencilSurface:
        ++segment.target_changes; break;
      case K::Resolve: ++out.resolves; close(); break;
      case K::Present: ++out.presents; close(); break;
      default: break;
    }
  }
  close();
  if(out.focus_matches!=1){out.focus_segment=0;out.focus={};}
  return out;
}
} // namespace hulk::eor::xdk
