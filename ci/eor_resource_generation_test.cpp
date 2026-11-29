#include "../native_port/src/eor_resource_generation.h"
#include <cassert>
#include <limits>
using namespace hulk::eor::gpu;
int main() {
  static_assert(NativePrewarmScanBudget(0)==0);
  static_assert(NativePrewarmScanBudget(4)==512);
  static_assert(NativePrewarmScanBudget(64)==512);
  static_assert(NativePrewarmScanBudget(128)==512);
  static_assert(NativePrewarmScanBudget(129)==516);
  static_assert(NativePrewarmScanBudget(1024)==4096);
  static_assert(NativePrewarmScanBudget(std::numeric_limits<std::size_t>::max())==4096);
  using U=NativeResourceUpdate;
  for(unsigned mask=0;mask<8;++mask) {
    const bool exists=mask&1u, device=mask&2u, pack=mask&4u;
    const auto expected=!exists || !device?U::Recreate:pack?U::Reuse:U::ReplaceShaderPack;
    assert(SelectNativeResourceUpdate(exists,device,pack)==expected);
  }
}
