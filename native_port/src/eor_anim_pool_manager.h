#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 826E5980..826E5998: initialize the four storage words and byte.
// Padding is intentionally untouched.
template<class Ops> void InitializeOriginalPoolStorage(std::uint32_t storage,Ops& ops) {
  for(std::uint32_t i=0;i<16u;i+=4u)ops.WriteWord(storage+i,0u);
  ops.WriteByte(storage+16u,0u);
}
// USA 826B248C..826B24E4. The lock and bulk zero operation are
// explicit backend calls. Manager must be valid writable storage.
// No concurrent publication or native lifetime guarantee.
template<class Ops> void InitializeOriginalPoolManager(std::uint32_t manager,Ops& ops) {
  InitializeOriginalPoolStorage(manager+224u,ops);
  ops.WriteWord(manager+232u,28u);
  ops.InitializePoolLock(manager+244u);
  ops.ZeroMemory(manager,212u);
  ops.WriteWord(manager+216u,0xffffffffu);
  ops.WriteWord(manager+212u,0u);
  ops.WriteWord(manager+220u,0u);
  ops.WriteWord(0x82ed2844u,1u);
  ops.WriteByte(manager+272u,0u);
}
// USA 826B2514..826B256C. Source-global tokens, not host addresses.
// Preserve initialization flag and publication order. This original
// check is not a C++ thread-safe singleton; do not use as one.
template<class Ops> std::uint32_t AcquireOriginalPoolManager(Ops& ops) {
  constexpr std::uint32_t published=0x82ed2840u,manager=0x82ed2848u;
  if(const auto existing=ops.ReadWord(published))return existing;
  const auto flags=ops.ReadWord(0x82ed2960u);
  ops.WriteByte(0x82ed295cu,1u);
  if(!(flags&1u)) {
    ops.WriteWord(0x82ed2960u,flags|1u);
    InitializeOriginalPoolManager(manager,ops);
    ops.RegisterPoolShutdown(0x82cc0710u);
  }
  ops.WriteWord(published,manager);
  return manager;
}
} // namespace hulk::eor::shared_anim
