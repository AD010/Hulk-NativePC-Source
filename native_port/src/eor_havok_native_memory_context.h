#pragma once

#include "eor_havok_native_backend.h"
#include "eor_havok_native_packfile_image.h"

#include <cstddef>
#include <memory>
#include <span>

namespace hulk::eor::havok {

// Root-memory composition recovered from USA root-thread setup. The default
// constructor owns the backing through the provider and shared heap. The span
// overload borrows storage, which must outlive all heaps and packfile images.
// Per-thread TLS callbacks are separate work.
class NativeHavokMemoryContext final {
public:
    static constexpr std::size_t kRootMemoryBytes=0x01A00000u;
    static constexpr std::size_t kRootGuardBytes=0x00004000u;
    static constexpr std::size_t kUsableUpperOffset=
        kRootMemoryBytes-kRootGuardBytes;
    static constexpr std::size_t kMinimumPoolPageBytes=4096u;

    NativeHavokMemoryContext();
    explicit NativeHavokMemoryContext(std::span<std::byte> root_memory);
    NativeHavokMemoryContext(const NativeHavokMemoryContext&)=delete;
    NativeHavokMemoryContext& operator=(const NativeHavokMemoryContext&)=delete;
    NativeHavokMemoryContext(NativeHavokMemoryContext&&)=delete;
    NativeHavokMemoryContext& operator=(NativeHavokMemoryContext&&)=delete;

    [[nodiscard]] NativeHavokBackend& Backend() noexcept { return backend_; }
    [[nodiscard]] NativeHavokStore& Store() noexcept { return store_; }
    [[nodiscard]] const std::shared_ptr<NativeHeap>& Heap() const noexcept {
        return heap_;
    }
    [[nodiscard]] std::size_t UpperOffsetBytes() const noexcept {
        return provider_->ReportedUpperOffset();
    }
    [[nodiscard]] std::size_t AvailableBytes() const noexcept {
        return provider_->AvailableBytes();
    }

private:
    explicit NativeHavokMemoryContext(std::shared_ptr<FixedRegionProvider> provider);
    // The shared heap may outlive this context through a packfile image.
    std::shared_ptr<FixedRegionProvider> provider_;
    std::shared_ptr<NativeHeap> heap_;
    NativeHavokBackend backend_;
    NativeHavokStore store_;
};

} // namespace hulk::eor::havok
