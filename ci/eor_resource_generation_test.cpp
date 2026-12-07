#include "../native_port/src/eor_resource_generation.h"
#include <cassert>
#include <limits>
using namespace hulk::eor::gpu;
int main() {
  static_assert(NativePrewarmScanBudget(0)==0);
  static_assert(NativePrewarmScanBudget(1)==32);
  static_assert(NativePrewarmScanBudget(4)==128);
  static_assert(NativePrewarmScanBudget(16)==512);
  static_assert(NativePrewarmScanBudget(64)==512);
  static_assert(NativePrewarmScanBudget(128)==512);
  static_assert(NativePrewarmScanBudget(129)==516);
  static_assert(NativePrewarmScanBudget(1024)==4096);
  static_assert(NativePrewarmScanBudget(std::numeric_limits<std::size_t>::max())==4096);
  static_assert(NativePrewarmAttemptBudget(0)==0);
  static_assert(NativePrewarmAttemptBudget(1)==1);
  static_assert(NativePrewarmAttemptBudget(4)==4);
  static_assert(NativePrewarmAttemptBudget(64)==64);
  static_assert(NativePrewarmAttemptBudget(std::numeric_limits<std::size_t>::max())==128);
  for(std::size_t n=0;n<100000u;++n) {
    const auto attempts=NativePrewarmAttemptBudget(n);
    const auto scan=NativePrewarmScanBudget(n);
    assert(attempts<=n && attempts<=128u && attempts<=scan && scan<=4096u);
    // Simulate the worst case: every admitted driver attempt fails.
    std::size_t tried=0;
    for(std::size_t remaining=scan;remaining && tried<attempts;--remaining)++tried;
    assert(tried==attempts);
  }
  // Intra-batch conflicts must see the first pending owner even when
  // the resident catalogue is empty. Resident owners take precedence.
  std::map<int,const int*> resident,pending;
  std::map<int,std::unique_ptr<int>> owners;
  int first=11,conflict=12,other=13;
  assert(!PriorMaterialGeneration(resident,pending,1,first));
  assert(PriorMaterialGeneration(resident,pending,1,conflict)==&first);
  assert(!PriorMaterialGeneration(resident,pending,2,other));
  assert(resident.empty() && pending.size()==2);
  PublishMaterialGeneration(owners,resident,1,std::make_unique<int>(first));
  assert(resident.at(1)==owners.at(1).get() && *resident.at(1)==11);
  assert(PriorMaterialGeneration(resident,pending,1,conflict)==owners.at(1).get());
  bool rejected=false;
  try {PublishMaterialGeneration(owners,resident,1,std::make_unique<int>(conflict));}
  catch(const std::invalid_argument&){rejected=true;}
  assert(rejected && *resident.at(1)==11 && owners.size()==1);
  // A damaged owner index must not cause a pointer to a destroyed object.
  owners.emplace(3,std::make_unique<int>(other));
  rejected=false;
  try {PublishMaterialGeneration(owners,resident,3,std::make_unique<int>(conflict));}
  catch(const std::logic_error&){rejected=true;}
  assert(rejected && !resident.contains(3) && *owners.at(3)==13);
  using U=NativeResourceUpdate;
  for(unsigned mask=0;mask<8;++mask) {
    const bool exists=mask&1u, device=mask&2u, pack=mask&4u;
    const auto expected=!exists || !device?U::Recreate:pack?U::Reuse:U::ReplaceShaderPack;
    assert(SelectNativeResourceUpdate(exists,device,pack)==expected);
  }
}
