#pragma once
#include <cstdint>
namespace rex {
class Memory {
 public:
  void* TranslateVirtual(uint32_t) const noexcept { return nullptr; }
  void* TranslatePhysical(uint32_t) const noexcept { return nullptr; }
  void* virtual_membase() const noexcept { return nullptr; }
  uint32_t GetPhysicalAddress(uint32_t) const noexcept { return UINT32_MAX; }
};
class Runtime {
 public:
  static const Runtime* instance() noexcept { return nullptr; }
  const Memory* memory() const noexcept { return nullptr; }
};
} // namespace rex
