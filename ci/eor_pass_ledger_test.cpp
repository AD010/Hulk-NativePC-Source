#include "../native_port/src/eor_pass_ledger.h"
#include <array>
#include <cassert>
enum class K {DrawVertices,DrawIndexedVertices,DrawVerticesUP,EndVertices,ClearF,SetRenderTarget,SetDepthStencilSurface,Resolve,Present,BeginTiling};
struct C {K kind;uint32_t draw_ordinal=UINT32_MAX;};
using hulk::eor::xdk::SummarizeObservedPasses;
int main(){
  const std::array<C,9> a{{{K::SetRenderTarget},{K::ClearF},{K::DrawIndexedVertices,0},{K::Resolve},{K::SetDepthStencilSurface},{K::EndVertices,1},{K::DrawVerticesUP},{K::Present},{K::BeginTiling}}};
  auto s=SummarizeObservedPasses(a,1);assert(s.segments==3&&s.draws==3&&s.resolves==1&&s.presents==1&&s.unassigned_draws==1&&s.focus_matches==1&&s.focus_segment==1&&s.focus.first==4&&s.focus.last==7&&s.focus.draws==2&&s.focus.target_changes==1);
  s=SummarizeObservedPasses(a,0);assert(s.focus_segment==0&&s.focus.clears==1&&s.focus.last==3);
  s=SummarizeObservedPasses(a);assert(!s.focus_matches);
  s=SummarizeObservedPasses(a,42);assert(!s.focus_matches);
  const std::array<C,3> duplicates{{{K::DrawVertices,0},{K::Resolve},{K::DrawVertices,0}}};
  s=SummarizeObservedPasses(duplicates,0);assert(s.focus_matches==2&&s.focus.draws==0&&s.segments==2);
  const std::array<C,0> empty{};s=SummarizeObservedPasses(empty);assert(!s.segments);
  const std::array<C,1> trailing{{{K::EndVertices,0}}};s=SummarizeObservedPasses(trailing,0);assert(s.segments==1&&s.focus_matches==1&&s.presents==0);
}
