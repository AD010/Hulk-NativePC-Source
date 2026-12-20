#include "eor_havok_native_memory_context.h"

#include <stdexcept>
#include <utility>

namespace hulk::eor::havok {

NativeHavokMemoryContext::NativeHavokMemoryContext(
    std::span<std::byte> root_memory)
    :provider_(std::make_shared<FixedRegionProvider>(root_memory)),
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

} // namespace hulk::eor::havok
