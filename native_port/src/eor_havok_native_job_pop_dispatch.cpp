#include "eor_havok_native_job_pop_dispatch.h"

#include <array>
#include <bit>
#include <cfenv>
#include <cstdint>
#include <limits>

namespace hulk::eor::havok {
namespace {

std::uint32_t ReadBe32(std::span<const std::byte> bytes,
                       std::size_t offset) noexcept {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset]))<<24u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u]))<<16u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u]))<<8u) |
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}

void WriteBe32(std::span<std::byte> bytes,std::size_t offset,
               std::uint32_t value) noexcept {
    bytes[offset]=std::byte((value>>24u)&0xffu);
    bytes[offset+1u]=std::byte((value>>16u)&0xffu);
    bytes[offset+2u]=std::byte((value>>8u)&0xffu);
    bytes[offset+3u]=std::byte(value&0xffu);
}

std::uint32_t AddVmxf32(std::uint32_t left_bits,
                        std::uint32_t right_bits) noexcept {
    const float left=std::bit_cast<float>(left_bits);
    const float right=std::bit_cast<float>(right_bits);
    // VADDFP rounds each lane independently to the active IEEE-754 mode.
    // The scope below pins that mode to round-to-nearest for this bounded
    // operation and restores the caller's environment before returning.
    volatile float rounded=left+right;
    return std::bit_cast<std::uint32_t>(static_cast<float>(rounded));
}

class NearestRoundingScope final {
public:
    NearestRoundingScope() noexcept : previous_(std::fegetround()) {
        valid_=previous_!=-1 &&
            (previous_==FE_TONEAREST || std::fesetround(FE_TONEAREST)==0);
    }
    ~NearestRoundingScope() noexcept {
        if(valid_ && previous_!=FE_TONEAREST)
            (void)std::fesetround(previous_);
    }
    [[nodiscard]] bool Valid() const noexcept {return valid_;}
private:
    int previous_=-1;
    bool valid_=false;
};

} // namespace

NativeHavokJobPopSelector7Status NativeHavokJobPopSelector7::Process(
    std::span<const std::byte> job_record) noexcept {
    using Status=NativeHavokJobPopSelector7Status;
    using Error=NativeHavokJobPopSelector7Error;
    last_error_.store(Error::None,std::memory_order_relaxed);

    if(job_record.size()!=NativeHavokJobQueue::kJobEntryBytes) {
        last_error_.store(Error::InvalidJobRecord,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(!prepared_context_address_) {
        last_error_.store(Error::NullPreparedContext,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(prepared_context_address_>
       (std::numeric_limits<std::uint32_t>::max)()-4u) {
        last_error_.store(Error::UnmappedPreparedContext,std::memory_order_relaxed);
        return Status::Rejected;
    }

    const std::uint32_t array_begin=ReadBe32(job_record,0x10u);
    const std::uint32_t array_end=ReadBe32(job_record,0x14u);

    try {
        std::lock_guard lock(address_space_.mutex_);

        // The selector-7 callback receives prepared-context object r28.
        // It loads the data pointer from *(r28), adds 0x1A0, then calls
        // 0x829161F0; that helper adds another 0x10 before its 16-byte
        // context copy. Therefore the actual four FP32 addends live at
        // *(prepared_context_object)+0x1B0, not r28+0x1B0.
        auto context_handle=address_space_.ResolveLocked(
            prepared_context_address_,4u);
        if(context_handle.size()!=4u) {
            last_error_.store(Error::UnmappedPreparedContext,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t context_data_address=ReadBe32(context_handle,0u);
        if(!context_data_address) {
            last_error_.store(Error::NullPreparedContext,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        if(context_data_address>
           (std::numeric_limits<std::uint32_t>::max)()-0x1b0u) {
            last_error_.store(Error::UnmappedPreparedContext,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        auto constants=address_space_.ResolveLocked(
            context_data_address+0x1b0u,16u);
        if(constants.size()!=16u) {
            last_error_.store(Error::UnmappedPreparedContext,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        std::array<std::uint32_t,4> addends{};
        for(std::size_t lane=0;lane<addends.size();++lane)
            addends[lane]=ReadBe32(constants,lane*4u);

        // USA passes a zero end pointer as the 0xFFFFFFFF sentinel. That is
        // intentionally not converted into an unbounded host walk: it is
        // rejected unless the original unsigned start>=end test is already
        // terminal, which is the only safe source-equivalent no-op.
        if(array_end==0u) {
            if(array_begin==0xffffffffu)return Status::NoOperation;
            last_error_.store(Error::UnboundedEndAddress,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        if(array_begin>=array_end)return Status::NoOperation;
        if(!array_begin) {
            last_error_.store(Error::NullArrayAddress,std::memory_order_relaxed);
            return Status::Rejected;
        }

        // First pass validates every source access before any byte is changed.
        // Each loop advances the original PPC cursor by 0x80 and is exclusive
        // of array_end. A final partially covered stride is accepted only if
        // its actual highest touched field (+0x5F) is mapped.
        std::uint32_t cursor=array_begin;
        while(cursor<array_end) {
            auto type_byte=address_space_.ResolveLocked(cursor,1u);
            if(type_byte.size()!=1u) {
                last_error_.store(Error::UnmappedArrayAddress,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            const auto type=std::to_integer<std::uint8_t>(type_byte[0]);
            if(type>3u) {
                last_error_.store(Error::UnsupportedRecordType,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            if(type==3u)break; // the USA tag-3 jump-table arm returns immediately

            if(cursor>(std::numeric_limits<std::uint32_t>::max)()-0x60u) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            auto record=address_space_.ResolveLocked(cursor,0x60u);
            if(record.size()!=0x60u) {
                last_error_.store(Error::UnmappedArrayAddress,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            if(cursor>(std::numeric_limits<std::uint32_t>::max)()-0x80u) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            cursor+=0x80u;
        }

        NearestRoundingScope rounding;
        if(!rounding.Valid()) {
            last_error_.store(Error::FloatingPointEnvironmentFailure,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }

        // Second pass performs the recovered switch actions. The first
        // record's type chooses one of three handlers; subsequent records
        // are re-dispatched independently at the next 0x80-byte boundary.
        cursor=array_begin;
        bool changed=false;
        while(cursor<array_end) {
            auto type_byte=address_space_.ResolveLocked(cursor,1u);
            const auto type=std::to_integer<std::uint8_t>(type_byte[0]);
            if(type==3u)break;

            auto record=address_space_.ResolveLocked(cursor,0x60u);
            if(type==0u) {
                for(std::size_t lane=0;lane<4u;++lane) {
                    const std::uint32_t input_bits=ReadBe32(record,0x10u+lane*4u);
                    WriteBe32(record,0x10u+lane*4u,
                              AddVmxf32(input_bits,addends[lane]));
                }
            }
            // The type-0 arm and the shared type-1/type-2 arm both clear
            // these two 16-byte vectors. Types 1/2 omit only the +0x10 VADDFP.
            for(std::size_t i=0;i<16u;++i) {
                record[0x40u+i]=std::byte{0};
                record[0x50u+i]=std::byte{0};
            }
            changed=true;

            if(cursor>(std::numeric_limits<std::uint32_t>::max)()-0x80u) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            cursor+=0x80u;
        }
        return changed?Status::Processed:Status::NoOperation;
    } catch(...) {
        last_error_.store(Error::UnmappedArrayAddress,std::memory_order_relaxed);
        return Status::Rejected;
    }
}

} // namespace hulk::eor::havok
