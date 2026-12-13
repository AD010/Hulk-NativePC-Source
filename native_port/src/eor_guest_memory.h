#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
namespace hulk::eor::guest_memory {
// Read from the pinned Win32 mapping of the original 32-bit guest address space.
// The implementation validates every touched page and catches access faults.
bool Read(void* guest_memory_base,uint32_t guest_address,std::byte* output,size_t length) noexcept;
std::optional<bool> Compare(void* guest_memory_base,uint32_t guest_address,
    const std::byte* expected,size_t length) noexcept;
// Direct XEXRecomp uses the verified 0xA0000000 VirtualFromPhysical alias;
// transitional ReXGlue retains its documented +4 GiB physical mapping.
bool ReadOriginalPhysical(void* guest_memory_base,uint32_t physical_address,
    std::byte* output,size_t length) noexcept;
} // namespace hulk::eor::guest_memory
