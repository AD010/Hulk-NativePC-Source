#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace hulk::eor::havok {

class NativeHavokWorkerTaskContextBuilder;

enum class NativeHavokWorkerTaskContextError : std::uint8_t {
    None, NullDestination, NullWorkerContext, AddressWrap, UnalignedDestination,
    UnmappedDestination, UnmappedWorkerContext, NullSourceContext,
    UnalignedSourceContext, SourceAddressMismatch, UnmappedSourceContext,
    FloatingPointEnvironmentFailure, InvalidWorkerSelector,
};
enum class NativeHavokWorkerTaskContextStatus : std::uint8_t { Built, Rejected };

// Exact data-write contract of USA worker-context preparation at 0x8253DD20.
// Destination +0/+4/+8 receive worker-context address, parent-context address,
// and the normalized CPU-worker selector (0 or 1), respectively.
class NativeHavokWorkerTaskContext final {
public:
    static constexpr std::size_t kDestinationBytes=0xC8u;
    static constexpr std::size_t kWorkerContextBytes=0x2C4u;
    static constexpr std::size_t kSourceContextBytes=0x70u;

private:
    // Only the FP-environment-guarded address-space builder may invoke the
    // resolved helper. Callers cannot bypass its PPC rounding contract.
    friend class NativeHavokWorkerTaskContextBuilder;

    [[nodiscard]] static NativeHavokWorkerTaskContextStatus BuildResolved(
        std::uint32_t destination_address,std::span<std::byte> destination,
        std::uint32_t worker_context_address,std::span<const std::byte> worker_context,
        std::uint32_t parent_context_address,std::uint32_t worker_selector,
        std::uint32_t source_context_address,std::span<const std::byte> source_context,
        NativeHavokWorkerTaskContextError& error) noexcept {
        constexpr std::uint64_t limit=std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;
        error=NativeHavokWorkerTaskContextError::None;
        if(!destination_address){error=NativeHavokWorkerTaskContextError::NullDestination;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(!worker_context_address){error=NativeHavokWorkerTaskContextError::NullWorkerContext;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(!source_context_address){error=NativeHavokWorkerTaskContextError::NullSourceContext;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(std::uint64_t(destination_address)+kDestinationBytes>limit ||
           std::uint64_t(worker_context_address)+kWorkerContextBytes>limit ||
           std::uint64_t(source_context_address)+kSourceContextBytes>limit){
            error=NativeHavokWorkerTaskContextError::AddressWrap;return NativeHavokWorkerTaskContextStatus::Rejected;
        }
        if(destination_address&0x0Fu){error=NativeHavokWorkerTaskContextError::UnalignedDestination;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(source_context_address&0x0Fu){error=NativeHavokWorkerTaskContextError::UnalignedSourceContext;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(destination.size()<kDestinationBytes){error=NativeHavokWorkerTaskContextError::UnmappedDestination;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(worker_context.size()<kWorkerContextBytes){error=NativeHavokWorkerTaskContextError::UnmappedWorkerContext;return NativeHavokWorkerTaskContextStatus::Rejected;}
        if(source_context.size()<kSourceContextBytes){error=NativeHavokWorkerTaskContextError::UnmappedSourceContext;return NativeHavokWorkerTaskContextStatus::Rejected;}

        const auto read32=[](std::span<const std::byte> b,std::size_t o) noexcept {
            return (std::uint32_t(std::to_integer<std::uint8_t>(b[o]))<<24u)|
                   (std::uint32_t(std::to_integer<std::uint8_t>(b[o+1u]))<<16u)|
                   (std::uint32_t(std::to_integer<std::uint8_t>(b[o+2u]))<<8u)|
                    std::uint32_t(std::to_integer<std::uint8_t>(b[o+3u]));
        };
        const auto readf=[&](std::span<const std::byte> b,std::size_t o) noexcept {
            return std::bit_cast<float>(read32(b,o));
        };
        const auto write32=[](std::span<std::byte> b,std::size_t o,std::uint32_t v) noexcept {
            b[o]=std::byte((v>>24u)&0xFFu);b[o+1u]=std::byte((v>>16u)&0xFFu);
            b[o+2u]=std::byte((v>>8u)&0xFFu);b[o+3u]=std::byte(v&0xFFu);
        };
        const auto writef=[&](std::span<std::byte> b,std::size_t o,float v) noexcept {
            write32(b,o,std::bit_cast<std::uint32_t>(v));
        };
        if(read32(worker_context,0x6Cu)!=source_context_address){
            error=NativeHavokWorkerTaskContextError::SourceAddressMismatch;
            return NativeHavokWorkerTaskContextStatus::Rejected;
        }

        std::array<std::byte,kSourceContextBytes> source{};
        std::copy_n(source_context.begin(),kSourceContextBytes,source.begin());
        const float scale10c=readf(worker_context,0x2ACu);
        const float scale11c=readf(worker_context,0x2BCu);
        const float scale110=readf(worker_context,0x2B0u);
        const float scale120=readf(worker_context,0x2C0u);
        const float scalar004=readf(worker_context,0x1A4u);
        const float scalar008=readf(worker_context,0x1A8u);
        const float scalar054=readf(worker_context,0x1F4u);
        const float scalar05c=readf(worker_context,0x1FCu);
        const std::uint32_t word198=read32(worker_context,0x198u);
        const std::uint32_t word19c=read32(worker_context,0x19Cu);
        // PPC fmuls rounds each multiply to FP32 before the next store.
        volatile float product11c10c=scale11c*scale10c;
        volatile float product11c120=scale11c*scale120;
        volatile float product054110=scalar054*scale110;
        volatile float product05c110=scalar05c*scale110;

        write32(destination,0x00u,worker_context_address);
        write32(destination,0x04u,parent_context_address);
        write32(destination,0x08u,worker_selector);
        // Five words, three aligned VMX blocks, two ld/std pairs, a byte,
        // and the final word. The gaps +0x14..+0x1F and +0x69..+0x6B stay owned.
        std::copy_n(source.begin(),0x14u,destination.begin()+0x10u);
        std::copy_n(source.begin()+0x20u,0x30u,destination.begin()+0x30u);
        std::copy_n(source.begin()+0x50u,0x18u,destination.begin()+0x60u);
        destination[0x78u]=source[0x68u];
        std::copy_n(source.begin()+0x6Cu,4u,destination.begin()+0x7Cu);
        writef(destination,0x80u,scale10c);
        writef(destination,0x84u,product11c10c);
        writef(destination,0x88u,scale110);
        write32(destination,0x8Cu,word198);
        write32(destination,0x90u,word19c);
        writef(destination,0x94u,scale120);
        writef(destination,0x98u,product11c120);
        writef(destination,0x9Cu,product054110);
        writef(destination,0xA0u,scalar008);
        writef(destination,0xA4u,product05c110);
        writef(destination,0xC0u,scalar004);
        writef(destination,0xC4u,scalar008);
        return NativeHavokWorkerTaskContextStatus::Built;
    }
};
} // namespace hulk::eor::havok
