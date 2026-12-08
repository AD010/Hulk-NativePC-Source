#pragma once
#include <optional>
namespace hulk::eor::gpu {
// Observe returns nullopt for an invalid/failed host fence observation,
// false for pending and true only for the exact required completion.
// The policy supplies the deadline/yield; never invoke a driver Wait()
// which could advance a CPU-side completion counter on Vulkan failure.
template<class Observe,class Continue>
bool WaitForObservedNativeFence(Observe&& observe,Continue&& keep_waiting) {
  for(;;) {
    const auto complete=observe();
    if(!complete)return false;
    if(*complete)return true;
    if(!keep_waiting())return false;
  }
}
} // namespace hulk::eor::gpu
