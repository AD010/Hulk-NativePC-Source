// Offline differential adapter. No original image data is compiled into it.
#include "../native_port/src/eor_havok_native_heap.h"
#include <array>
#include <cstdint>

#if defined(_WIN32)
#define HULK_PROBE_EXPORT __declspec(dllexport)
#else
#define HULK_PROBE_EXPORT
#endif

extern "C" HULK_PROBE_EXPORT int ProbeHavokProviderCursor(
    uint32_t initial,uint32_t offset,uint32_t requested,uint32_t* result,
    uint32_t* upper,uint32_t* available,uint32_t* acquired,uint32_t* size) {
    using hulk::eor::havok::FixedRegionProvider;
    if(!result||!upper||!available||!acquired||!size)return 0;
    alignas(4096) std::array<std::byte,8192> storage{};
    FixedRegionProvider provider(storage);
    std::size_t claimed=0;
    if(initial==UINT32_MAX){
        FixedRegionProvider::Region region{};
        if(!provider.AcquireWholeRegion(storage.size(),region)||
           !provider.ReleaseWholeRegion(region.size))return 0;
    }else if(!provider.ClaimPrefix(provider.Base(),initial,claimed))return 0;
    *result=provider.SetUpperOffset(offset)?1u:0u;
    *upper=static_cast<uint32_t>(provider.ReportedUpperOffset());
    *available=static_cast<uint32_t>(provider.AvailableBytes());
    FixedRegionProvider::Region region{};
    *acquired=provider.AcquireWholeRegion(requested,region)?1u:0u;
    *size=static_cast<uint32_t>(region.size);
    return 1;
}
