#include "eor_havok_native_memory_context.h"

#include <stdexcept>
#include <utility>

namespace hulk::eor::havok {

NativeHavokMemoryContext::NativeHavokMemoryContext()
    :NativeHavokMemoryContext(FixedRegionProvider::CreateOwned(kRootMemoryBytes)) {}

NativeHavokMemoryContext::NativeHavokMemoryContext(std::span<std::byte> root_memory)
    :NativeHavokMemoryContext(std::make_shared<FixedRegionProvider>(root_memory)) {}

NativeHavokMemoryContext::NativeHavokMemoryContext(
    std::shared_ptr<FixedRegionProvider> provider)
    :provider_(std::move(provider)),
     heap_(std::make_shared<NativeHeap>(provider_)),
     backend_(heap_),
     store_(heap_) {
    if(provider_->Capacity()!=kRootMemoryBytes)
        throw std::invalid_argument(
            "Native Havok root backing span must be exactly 0x01A00000 aligned bytes");
    if(!provider_->SetUpperOffset(kUsableUpperOffset))
        throw std::invalid_argument(
            "Native Havok root backing span cannot apply the original 0x4000 upper guard");
}

bool NativeHavokMemoryContext::InstallRootThreadOwner() noexcept {
    if (root_thread_memory_) {
        // A worker scope can replace this owner's TLS reference and later
        // clear the slot to null. The root caller explicitly republishes its
        // still-owned context when execution returns from that worker.
        return root_thread_memory_->InstallCurrentThread();
    }
    try {
        auto owner = std::make_unique<NativeHavokThreadMemory>(
            backend_, NativeHavokThreadMemory::kDefaultCacheLimit);
        if (!owner->InstallCurrentThread()) {
            return false;
        }
        root_thread_memory_ = std::move(owner);
        return true;
    } catch (...) {
        return false;
    }
}

bool NativeHavokMemoryContext::UninstallRootThreadOwner() noexcept {
    if (!root_thread_memory_) {
        return true;
    }
    if (NativeHavokThreadMemory::Current() != root_thread_memory_.get() ||
        !root_thread_memory_->UninstallCurrentThread()) {
        return false;
    }
    root_thread_memory_.reset();
    return true;
}

} // namespace hulk::eor::havok
