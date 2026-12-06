#pragma once
#include "eor_anim_native_auxiliary_refs.h"
#include <array>
#include <cstdlib>
#include <thread>

inline void TestNativeAnimationAuxiliaryReferences() {
  using namespace hulk::eor::shared_anim;
  using namespace hulk::eor::ordered_table;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::array<InsertNode,8> nodes{};
    unsigned allocated=0,released=0;
    bool fail=false;
    InsertNode* AllocateReferenceNode(){if(fail)return nullptr;if(allocated>=nodes.size())std::abort();return &nodes[allocated++];}
    void ReleaseReferenceNode(InsertNode&){++released;}
  } ops;
  InsertTable table;
  std::recursive_mutex lock;
  constexpr U key=0x80000000u;
  ops.fail=true;
  check(RetainNativeAuxiliaryReference(table,lock,key,ops)==1u && !table.root);
  ops.fail=false;
  check(ReleaseNativeAuxiliaryReference(table,lock,key,ops)==0u);
  {
    // Calls made while the manager lock is already held must not deadlock.
    const std::lock_guard<std::recursive_mutex> held(lock);
    check(RetainNativeAuxiliaryReference(table,lock,key,ops)==1u);
    check(RetainNativeAuxiliaryReference(table,lock,key,ops)==2u);
    check(ReleaseNativeAuxiliaryReference(table,lock,key,ops)==2u);
  }
  // Keep one reference alive across all worker operations, so the test
  // does not conflate synchronization with a new allocator policy.
  std::array<std::thread,4> workers;
  for(auto& worker:workers)worker=std::thread([&]{
    for(unsigned i=0;i<10000u;++i){
      check(RetainNativeAuxiliaryReference(table,lock,key,ops)>=2u);
      check(ReleaseNativeAuxiliaryReference(table,lock,key,ops)>=2u);
    }
  });
  for(auto& worker:workers)worker.join();
  check(table.root && table.root->value==1u && ops.allocated==1u && ops.released==0u);
  check(ReleaseNativeAuxiliaryReference(table,lock,key,ops)==1u && !table.root && !table.head && ops.released==1u);
  // Original 32-bit modulo arithmetic is retained, including zero count.
  check(RetainNativeAuxiliaryReference(table,lock,key,ops)==1u);
  table.root->value=0xffffffffu;
  check(RetainNativeAuxiliaryReference(table,lock,key,ops)==0u);
  check(ReleaseNativeAuxiliaryReference(table,lock,key,ops)==0u && table.root->value==0xffffffffu);
  table.root->value=1u;
  check(ReleaseNativeAuxiliaryReference(table,lock,key,ops)==1u && !table.root);
}
