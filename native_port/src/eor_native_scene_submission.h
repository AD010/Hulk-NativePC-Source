#pragma once
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>

namespace hulk::eor::native {
// One host scene, potentially recorded over several source segments.
// The caller owns the GPU backend, verified target graph, frame resources
// and shader bindings for the entire lifetime. No fence or Present is
// inferred from recording a segment. This class never retries GPU writes.
template<class Frame,class Draw,class Backend>
class NativeSceneSubmission final {
 public:
  NativeSceneSubmission(const Frame& frame,Backend& backend) noexcept
      :frame_(frame),backend_(backend) {}
  NativeSceneSubmission(const NativeSceneSubmission&)=delete;
  NativeSceneSubmission& operator=(const NativeSceneSubmission&)=delete;
  ~NativeSceneSubmission() noexcept {Abort();}
  void Begin() {
    if(state_!=State::Fresh)throw std::logic_error("Native scene already started or closed");
    state_=State::Open; // a failed driver bind may already modify state
    try {
      if(!backend_.BeginScene(frame_.world,frame_.samples))
        throw std::runtime_error("Cannot allocate native scene attachments");
    } catch(...) {Abort();throw;}
  }
  // Record only already validated, immutable Draws, in exact source order.
  // No scene reopen or final Resolve/Composite at a segment boundary.
  void Append(std::size_t first,std::span<const Draw> draws) {
    if(state_!=State::Open)throw std::logic_error("Native scene is not open");
    try {
      if(first!=recorded_ || draws.size()>std::size_t(-1)-recorded_)
        throw std::invalid_argument("Native scene Draw range is discontinuous");
      for(const auto& draw:draws) {
        if(!backend_.DrawIndexed(draw))
          throw std::runtime_error("Native indexed draw submission failed at batch index "+
              std::to_string(recorded_)+" (source frame "+
              std::to_string(draw.source_frame)+", ordinal "+
              std::to_string(draw.source_ordinal)+")");
        ++recorded_;
      }
    } catch(...) {Abort();throw;}
  }
  void Finish(std::size_t expected_draws) {
    if(state_!=State::Open)throw std::logic_error("Native scene is not open");
    try {
      if(recorded_!=expected_draws)
        throw std::invalid_argument("Incomplete native scene Draw sequence");
      if(!backend_.ResolveScene(frame_.world))
        throw std::runtime_error("Native scene finish / MSAA resolve failed");
      if(!backend_.Composite(frame_.composite,frame_.backbuffer))
        throw std::runtime_error("Native scene composite failed");
      state_=State::Finished;
    } catch(...) {Abort();throw;}
  }
  void Abort() noexcept {
    if(state_!=State::Open)return;
    state_=State::Failed;
    backend_.AbortScene();
  }
  std::size_t Recorded() const noexcept {return recorded_;}
 private:
  enum class State {Fresh,Open,Finished,Failed};
  Frame frame_;
  Backend& backend_;
  State state_=State::Fresh;
  std::size_t recorded_=0;
};
} // namespace hulk::eor::native
