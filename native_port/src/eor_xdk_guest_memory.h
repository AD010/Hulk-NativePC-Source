#pragma once
#include <cstddef>
#include <cstdint>
namespace hulk::eor::xdk {
#ifdef _WIN32
bool CompareExchangeGuestWord(uintptr_t address,uint32_t expected,uint32_t replacement) noexcept;
#endif
bool ReadGuest(void* state,uint32_t address,std::byte* output,size_t length) noexcept;
bool ReadOriginalPhysical(void* base,uint32_t address,std::byte* out,size_t size) noexcept;
} // namespace hulk::eor::xdk
