#include "eor_havok_native_job_pop_dispatch.h"
#include "eor_havok_motion_accumulator.h"

#include <array>
#include <bit>
#include <cfenv>
#include <cstdint>
#include <limits>
#include <vector>

namespace hulk::eor::havok {
namespace {

std::uint32_t ReadBe32(std::span<const std::byte> bytes,
                       std::size_t offset) noexcept;
void WriteBe32(std::span<std::byte> bytes,std::size_t offset,
               std::uint32_t value) noexcept;

std::uint16_t ReadBe16(std::span<const std::byte> bytes,
                       std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        (std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset]))<<8u) |
        std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset+1u])));
}

void WriteBe16(std::span<std::byte> bytes,std::size_t offset,
               std::uint16_t value) noexcept {
    bytes[offset]=std::byte((value>>8u)&0xFFu);
    bytes[offset+1u]=std::byte(value&0xFFu);
}

float ReadBeFloat(std::span<const std::byte> bytes,std::size_t offset) noexcept {
    return std::bit_cast<float>(ReadBe32(bytes,offset));
}

void WriteBeFloat(std::span<std::byte> bytes,std::size_t offset,float value) noexcept {
    WriteBe32(bytes,offset,std::bit_cast<std::uint32_t>(value));
}

native::Vector4 ReadBeVector4(std::span<const std::byte> bytes,
                              std::size_t offset) noexcept {
    native::Vector4 value{};
    for(std::size_t lane=0;lane<4u;++lane)
        value[lane]=ReadBeFloat(bytes,offset+lane*4u);
    return value;
}

void WriteBeVector4(std::span<std::byte> bytes,std::size_t offset,
                    const native::Vector4& value) noexcept {
    for(std::size_t lane=0;lane<4u;++lane)
        WriteBeFloat(bytes,offset+lane*4u,value[lane]);
}

native::RigidMotion ReadNativeRigidMotion(
    std::span<const std::byte> bytes,std::uint8_t type) noexcept {
    native::RigidMotion motion{};
    motion.type=static_cast<native::MotionType>(type);
    // The USA matrix helper reads three 3-float columns at motion+0x10,
    // +0x20 and +0x30. Transpose() then emits homogeneous output columns
    // with w=1, matching the field-copy helper at 0x824CE160.
    for(std::size_t column=0;column<3u;++column) {
        for(std::size_t row=0;row<3u;++row)
            motion.state.transform_rotation.column[column][row]=
                ReadBeFloat(bytes,0x10u+column*0x10u+row*4u);
        motion.state.transform_rotation.column[column][3]=0.0f;
    }
    motion.state.center_of_mass0=ReadBeVector4(bytes,0x50u);
    motion.state.center_of_mass1=ReadBeVector4(bytes,0x60u);
    motion.state.linear_damping=ReadBeFloat(bytes,0xB4u);
    motion.state.angular_damping=ReadBeFloat(bytes,0xB8u);
    motion.state.deactivation_class=
        std::to_integer<std::uint8_t>(bytes[0xBEu]);
    motion.inertia_and_mass_inverse=ReadBeVector4(bytes,0xC0u);
    motion.linear_velocity=ReadBeVector4(bytes,0xD0u);
    motion.angular_velocity=ReadBeVector4(bytes,0xE0u);
    return motion;
}

void WriteNativeAccumulator(
    std::span<std::byte> bytes,
    const native::VelocityAccumulator& accumulator,
    bool write_deactivation_class) noexcept {
    // These stores follow the USA PPC helper exactly. In particular, no
    // write targets +0x02..+0x0F: type padding, caller-owned gravity at +0x08,
    // and vector-alignment padding remain untouched in mapped guest memory.
    bytes[0]=std::byte(static_cast<std::uint8_t>(accumulator.type));
    bytes[1]=std::byte(accumulator.type_auxiliary);
    if(write_deactivation_class)
        WriteBe32(bytes,4u,accumulator.deactivation_class);
    WriteBeVector4(bytes,0x10u,accumulator.linear_velocity);
    WriteBeVector4(bytes,0x20u,accumulator.angular_velocity);
    WriteBeVector4(bytes,0x30u,accumulator.inverse_masses);
    WriteBeVector4(bytes,0x40u,accumulator.scratch0);
    for(std::size_t column=0;column<3u;++column)
        WriteBeVector4(bytes,0x50u+column*0x10u,
                       accumulator.scratch123.column[column]);
}

bool IsProcessedMotionType(std::uint8_t type) noexcept {
    // USA MotionType values 0..9 are valid. Dynamic(1) and MAX_ID(10)
    // bypass all accumulator stores; values above the enum bound do too.
    return type<=9u && type!=1u;
}

bool IsDampedMotionType(std::uint8_t type) noexcept {
    return type==0u || (type>=2u && type<=5u) || type==8u || type==9u;
}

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

NativeHavokWorkerTaskContextStatus NativeHavokWorkerTaskContextBuilder::Build(
    std::uint32_t destination_context_address,
    std::uint32_t worker_context_address,
    std::uint32_t parent_context_address,
    std::uint32_t worker_selector) noexcept {
    using Error=NativeHavokWorkerTaskContextError;
    using Status=NativeHavokWorkerTaskContextStatus;
    constexpr std::uint64_t limit=std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;
    last_error_.store(Error::None,std::memory_order_relaxed);
    // USA caller 0x82530C78 normalizes *(r4) to exactly 0 or 1 before
    // passing r4 through 0x82530990 into 0x8253DD20 (destination +0x08).
    if(worker_selector>=2u){
        last_error_.store(Error::InvalidWorkerSelector,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(!destination_context_address){last_error_.store(Error::NullDestination,std::memory_order_relaxed);return Status::Rejected;}
    if(!worker_context_address){last_error_.store(Error::NullWorkerContext,std::memory_order_relaxed);return Status::Rejected;}
    if(std::uint64_t(destination_context_address)+NativeHavokWorkerTaskContext::kDestinationBytes>limit ||
       std::uint64_t(worker_context_address)+NativeHavokWorkerTaskContext::kWorkerContextBytes>limit){
        last_error_.store(Error::AddressWrap,std::memory_order_relaxed);return Status::Rejected;
    }
    if(destination_context_address&0x0Fu){last_error_.store(Error::UnalignedDestination,std::memory_order_relaxed);return Status::Rejected;}
    // PPC fmuls in 0x8253DD20 uses the original round-to-nearest FP mode.
    // Isolate the helper from a caller's rounding mode and restore it on exit.
    NearestRoundingScope rounding;
    if(!rounding.Valid()){
        last_error_.store(Error::FloatingPointEnvironmentFailure,std::memory_order_relaxed);
        return Status::Rejected;
    }
    try{
        std::lock_guard lock(address_space_.mutex_);
        auto destination=address_space_.ResolveLocked(destination_context_address,NativeHavokWorkerTaskContext::kDestinationBytes);
        if(destination.size()!=NativeHavokWorkerTaskContext::kDestinationBytes){last_error_.store(Error::UnmappedDestination,std::memory_order_relaxed);return Status::Rejected;}
        auto worker=address_space_.ResolveLocked(worker_context_address,NativeHavokWorkerTaskContext::kWorkerContextBytes);
        if(worker.size()!=NativeHavokWorkerTaskContext::kWorkerContextBytes){last_error_.store(Error::UnmappedWorkerContext,std::memory_order_relaxed);return Status::Rejected;}
        const std::span<const std::byte> worker_const(worker.data(),worker.size());
        const std::uint32_t source_address=ReadBe32(worker_const,0x6Cu);
        if(!source_address){last_error_.store(Error::NullSourceContext,std::memory_order_relaxed);return Status::Rejected;}
        if(source_address&0x0Fu){last_error_.store(Error::UnalignedSourceContext,std::memory_order_relaxed);return Status::Rejected;}
        if(std::uint64_t(source_address)+NativeHavokWorkerTaskContext::kSourceContextBytes>limit){last_error_.store(Error::AddressWrap,std::memory_order_relaxed);return Status::Rejected;}
        auto source=address_space_.ResolveLocked(source_address,NativeHavokWorkerTaskContext::kSourceContextBytes);
        if(source.size()!=NativeHavokWorkerTaskContext::kSourceContextBytes){last_error_.store(Error::UnmappedSourceContext,std::memory_order_relaxed);return Status::Rejected;}
        Error error=Error::None;
        const auto status=NativeHavokWorkerTaskContext::BuildResolved(
            destination_context_address,destination,worker_context_address,worker_const,
            parent_context_address,worker_selector,source_address,
            std::span<const std::byte>(source.data(),source.size()),error);
        last_error_.store(error,std::memory_order_relaxed);
        return status;
    }catch(...){
        last_error_.store(Error::UnmappedWorkerContext,std::memory_order_relaxed);
        return Status::Rejected;
    }
}

NativeHavokJobPopSelector0Status NativeHavokJobPopSelector0::Process(
    NativeHavokJobQueue::JobQueueEntry& job_in,
    NativeHavokJobQueue::JobQueueEntry& job_out) noexcept {
    using Status=NativeHavokJobPopSelector0Status;
    using Error=NativeHavokJobPopSelector0Error;
    last_error_.store(Error::None,std::memory_order_relaxed);

    if(&job_in==&job_out) {
        last_error_.store(Error::AliasedInputOutput,std::memory_order_relaxed);
        return Status::Rejected;
    }
    const std::span<const std::byte> input(job_in.data);
    if(ReadBe16(input,0u)!=0u) {
        last_error_.store(Error::UnsupportedSubtype,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(!world_user_data_address_) {
        last_error_.store(Error::NullWorldUserData,std::memory_order_relaxed);
        return Status::Rejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        constexpr std::uint64_t kAddressLimit=
            std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;
        const std::uint64_t table_field_address=
            std::uint64_t(world_user_data_address_)+0x28u;
        if(table_field_address+4u>kAddressLimit) {
            last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto table_field=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(table_field_address),4u);
        if(table_field.size()!=4u) {
            last_error_.store(Error::UnmappedWorldUserData,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t table_base=ReadBe32(table_field,0u);
        if(!table_base) {
            last_error_.store(Error::NullPointerTable,std::memory_order_relaxed);
            return Status::Rejected;
        }

        const std::uint16_t table_index=ReadBe16(input,2u);
        const std::uint64_t table_entry_address=
            std::uint64_t(table_base)+std::uint64_t(table_index)*4u;
        if(table_entry_address+4u>kAddressLimit) {
            last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto table_entry=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(table_entry_address),4u);
        if(table_entry.size()!=4u) {
            last_error_.store(Error::UnmappedPointerTableEntry,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t selected_target=ReadBe32(table_entry,0u);
        const std::uint32_t item_count=ReadBe32(input,0x10u);
        const bool split=std::bit_cast<std::int32_t>(item_count)>1;

        // The outer 0x8253D868 callback copies the entry before this helper.
        job_out=job_in;
        WriteBe32(job_out.data,4u,selected_target);
        if(!split)return Status::PopCurrentEntry;

        const std::uint16_t next_index=static_cast<std::uint16_t>(
            std::uint32_t(table_index)+1u);
        WriteBe16(job_in.data,2u,next_index);
        WriteBe32(job_in.data,0x10u,item_count-1u);
        WriteBe32(job_out.data,0x10u,1u);
        return Status::KeepRemainder;
    } catch(...) {
        last_error_.store(Error::UnmappedPointerTableEntry,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }
}

NativeHavokJobPopSelector1Status NativeHavokJobPopSelector1::Process(
    NativeHavokJobQueue::JobQueueEntry& job_in,
    NativeHavokJobQueue::JobQueueEntry& job_out) noexcept {
    using Status=NativeHavokJobPopSelector1Status;
    using Error=NativeHavokJobPopSelector1Error;
    last_error_.store(Error::None,std::memory_order_relaxed);

    if(&job_in==&job_out) {
        last_error_.store(Error::AliasedInputOutput,std::memory_order_relaxed);
        return Status::Rejected;
    }
    const std::span<const std::byte> input(job_in.data);
    if(ReadBe16(input,0u)!=1u) {
        last_error_.store(Error::UnsupportedSubtype,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(!world_user_data_address_) {
        last_error_.store(Error::NullWorldUserData,std::memory_order_relaxed);
        return Status::Rejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        constexpr std::uint64_t kAddressLimit=
            std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;

        // PPC: r4 = *(r3+0x4c) + 0x28; selector 1 loads *(r4) as its table.
        const std::uint64_t table_field_address=
            std::uint64_t(world_user_data_address_)+0x28u;
        if(table_field_address+4u>kAddressLimit) {
            last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto table_field=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(table_field_address),4u);
        if(table_field.size()!=4u) {
            last_error_.store(Error::UnmappedWorldUserData,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t table_base=ReadBe32(table_field,0u);
        if(!table_base) {
            last_error_.store(Error::NullPointerTable,std::memory_order_relaxed);
            return Status::Rejected;
        }

        const std::uint16_t table_index=ReadBe16(input,2u);
        const std::uint64_t table_entry_address=
            std::uint64_t(table_base)+std::uint64_t(table_index)*4u;
        if(table_entry_address+4u>kAddressLimit) {
            last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto table_entry=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(table_entry_address),4u);
        if(table_entry.size()!=4u) {
            last_error_.store(Error::UnmappedPointerTableEntry,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t selected_target=ReadBe32(table_entry,0u);

        const std::uint16_t first_entity_index=ReadBe16(input,0x14u);
        const std::uint16_t entity_count=ReadBe16(input,0x16u);
        const bool split=entity_count>0x80u;

        // 0x8253D868 performs the 0x80-byte copy before calling this handler.
        // Commit only after every required address has been resolved.
        job_out=job_in;
        WriteBe32(job_out.data,4u,selected_target);
        if(!split)return Status::PopCurrentEntry;

        // The PPC uses addi/addis then sth: the stored values are the low
        // 16 bits, including wraparound, not a saturated count.
        const std::uint16_t remainder_first=static_cast<std::uint16_t>(
            std::uint32_t(first_entity_index)+0x80u);
        const std::uint16_t remainder_count=static_cast<std::uint16_t>(
            std::uint32_t(entity_count)-0x80u);
        WriteBe16(job_in.data,0x14u,remainder_first);
        WriteBe16(job_in.data,0x16u,remainder_count);
        WriteBe16(job_out.data,0x16u,0x80u);
        return Status::KeepRemainder;
    } catch(...) {
        last_error_.store(Error::UnmappedPointerTableEntry,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }
}

NativeHavokJobPopSelector12FallbackStatus
NativeHavokJobPopSelector12Fallback::Process(
    NativeHavokJobQueue::JobQueueEntry& job_in,
    NativeHavokJobQueue::JobQueueEntry& job_out) noexcept {
    using Status=NativeHavokJobPopSelector12FallbackStatus;
    using Error=NativeHavokJobPopSelector12FallbackError;
    last_error_.store(Error::None,std::memory_order_relaxed);
    if(&job_in==&job_out) {
        last_error_.store(Error::AliasedInputOutput,std::memory_order_relaxed);
        return Status::Rejected;
    }
    const std::span<const std::byte> input(job_in.data);
    if(ReadBe16(input,0u)!=12u) {
        last_error_.store(Error::UnsupportedSubtype,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(!world_user_data_address_) {
        last_error_.store(Error::NullWorldUserData,std::memory_order_relaxed);
        return Status::Rejected;
    }

    try {
        std::unique_lock lock(address_space_.mutex_);
        constexpr std::uint64_t kAddressLimit=
            std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;
        const std::uint64_t table_field_address=
            std::uint64_t(world_user_data_address_)+0x28u;
        if(table_field_address+4u>kAddressLimit) {
            last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto table_field=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(table_field_address),4u);
        if(table_field.size()!=4u) {
            last_error_.store(Error::UnmappedWorldUserData,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t table_base=ReadBe32(table_field,0u);
        if(!table_base) {
            last_error_.store(Error::NullPointerTable,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint16_t table_index=ReadBe16(input,2u);
        const std::uint64_t table_entry_address=
            std::uint64_t(table_base)+std::uint64_t(table_index)*4u;
        if(table_entry_address+4u>kAddressLimit) {
            last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto table_entry=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(table_entry_address),4u);
        if(table_entry.size()!=4u) {
            last_error_.store(Error::UnmappedPointerTableEntry,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t selected_target=ReadBe32(table_entry,0u);
        if(!selected_target) {
            last_error_.store(Error::UnmappedPointerTableEntry,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }

        const std::uint32_t state_address=ReadBe32(input,8u);
        if(state_address!=0u) {
            const std::uint64_t count_address=
                std::uint64_t(state_address)+0x60u;
            if(count_address+4u>kAddressLimit) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const auto count_bytes=address_space_.ResolveLocked(
                static_cast<std::uint32_t>(count_address),4u);
            if(count_bytes.size()!=4u) {
                last_error_.store(Error::UnmappedStateCounter,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            const std::uint32_t dynamic_count=ReadBe32(count_bytes,0u);
            if(dynamic_count!=0u) {
                if(!dynamic_batch_) {
                    last_error_.store(Error::DynamicBatchUnavailable,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }
                if(dynamic_batch_->TaskTargetAddress()!=selected_target) {
                    last_error_.store(Error::DynamicBatchTargetMismatch,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }
                if(std::uint64_t(state_address)+0x68u>kAddressLimit) {
                    last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                    return Status::Rejected;
                }
                const auto state=address_space_.ResolveLocked(state_address,0x68u);
                if(state.size()!=0x68u) {
                    last_error_.store(Error::UnmappedStateCounter,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }

                const std::uint32_t source_array_address=ReadBe32(state,0x5Cu);
                const std::uint64_t source_bytes64=
                    std::uint64_t(dynamic_count)*sizeof(std::uint32_t);
                if(!source_array_address ||
                   source_bytes64>std::numeric_limits<std::size_t>::max() ||
                   std::uint64_t(source_array_address)+source_bytes64>kAddressLimit) {
                    last_error_.store(source_array_address
                        ?Error::AddressWrap:Error::UnmappedDynamicSourceArray,
                        std::memory_order_relaxed);
                    return Status::Rejected;
                }
                const std::size_t source_bytes=static_cast<std::size_t>(source_bytes64);
                const auto source_array=address_space_.ResolveLocked(
                    source_array_address,source_bytes);
                if(source_array.size()!=source_bytes) {
                    last_error_.store(Error::UnmappedDynamicSourceArray,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }

                const std::uint32_t capacity_flags=ReadBe32(state,0x64u);
                const bool owns_source_array=(capacity_flags&0x80000000u)!=0u;
                const std::uint32_t capacity=capacity_flags&0x7fffffffu;
                std::size_t release_bytes=0u;
                if(owns_source_array) {
                    const std::uint64_t release_bytes64=
                        std::uint64_t(capacity)*sizeof(std::uint32_t);
                    if(capacity<dynamic_count ||
                       release_bytes64>std::numeric_limits<std::size_t>::max() ||
                       release_bytes64>std::numeric_limits<std::uint32_t>::max()) {
                        last_error_.store(Error::InvalidOwnedArrayCapacity,
                                          std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                    if(!release_owned_array_) {
                        last_error_.store(Error::OwnedArrayReleaseUnavailable,
                                          std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                    release_bytes=static_cast<std::size_t>(release_bytes64);
                    const auto owner=address_space_.regions_.find(source_array_address);
                    if(owner==address_space_.regions_.end() ||
                       owner->second.size()!=release_bytes) {
                        last_error_.store(Error::OwnedArrayMappingNotExact,
                                          std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                }

                std::vector<std::uint32_t> object_addresses;
                std::vector<std::span<std::byte>> index_fields;
                object_addresses.reserve(dynamic_count);
                index_fields.reserve(dynamic_count);
                for(std::uint32_t i=0u;i<dynamic_count;++i) {
                    const auto object_address=ReadBe32(source_array,
                        static_cast<std::size_t>(i)*4u);
                    if(!object_address ||
                       std::uint64_t(object_address)+0x22u>kAddressLimit) {
                        last_error_.store(Error::UnmappedDynamicObject,
                                          std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                    const auto index_field=address_space_.ResolveLocked(
                        object_address+0x20u,2u);
                    if(index_field.size()!=2u) {
                        last_error_.store(Error::UnmappedDynamicObject,
                                          std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                    object_addresses.push_back(object_address);
                    index_fields.push_back(index_field);
                }

                std::uint32_t first_index=0u;
                if(!dynamic_batch_->AppendBatch(object_addresses,first_index)) {
                    last_error_.store(Error::DynamicBatchAppendFailed,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }

                job_out=job_in;
                WriteBe32(job_out.data,4u,selected_target);
                for(std::uint32_t i=0u;i<dynamic_count;++i) {
                    WriteBe16(index_fields[i],0u,
                        static_cast<std::uint16_t>(first_index+i));
                }
                WriteBe32(state,0x0Cu,ReadBe32(state,0x0Cu)+dynamic_count);
                WriteBe32(state,0x10u,ReadBe32(state,0x10u)+dynamic_count);
                WriteBe32(state,0x5Cu,0u);
                WriteBe32(state,0x60u,0u);
                WriteBe32(state,0x64u,capacity_flags|0x80000000u);
                WriteBe16(job_in.data,0x10u,static_cast<std::uint16_t>(dynamic_count));

                if(owns_source_array) {
                    address_space_.regions_.erase(source_array_address);
                    const auto release=release_owned_array_;
                    void* const context=release_context_;
                    lock.unlock();
                    release(context,source_array_address,release_bytes,22u);
                }
                return Status::KeepRemainder;
            }
        }

        const std::uint16_t item_count=ReadBe16(input,0x10u);
        job_out=job_in;
        WriteBe32(job_out.data,4u,selected_target);
        if(item_count<=1u)return Status::PopCurrentEntry;
        WriteBe16(job_in.data,2u,static_cast<std::uint16_t>(
            std::uint32_t(table_index)+1u));
        WriteBe16(job_in.data,0x10u,static_cast<std::uint16_t>(
            std::uint32_t(item_count)-1u));
        WriteBe16(job_out.data,0x10u,1u);
        return Status::KeepRemainder;
    } catch(...) {
        last_error_.store(Error::DynamicBatchAppendFailed,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }
}

NativeHavokJobPopSimpleSelectorsStatus
NativeHavokJobPopSimpleSelectors::Process(
    NativeHavokJobQueue::JobQueueEntry& job_in,
    NativeHavokJobQueue::JobQueueEntry& job_out) noexcept {
    using Status=NativeHavokJobPopSimpleSelectorsStatus;
    using Error=NativeHavokJobPopSimpleSelectorsError;
    last_error_.store(Error::None,std::memory_order_relaxed);

    if(&job_in==&job_out) {
        last_error_.store(Error::AliasedInputOutput,std::memory_order_relaxed);
        return Status::Rejected;
    }
    const std::span<const std::byte> input(job_in.data);
    const std::uint16_t subtype=ReadBe16(input,0u);
    switch(subtype) {
    case 2u: case 3u: case 4u: case 5u: case 6u:
    case 7u: case 8u: case 9u: case 10u: case 11u:
    case 13u: case 14u:
        break;
    default:
        last_error_.store(Error::UnsupportedSubtype,std::memory_order_relaxed);
        return Status::Rejected;
    }
    // Subtypes 3, 6 and 14 enter the shared PPC copy+lookup helper
    // at 0x8253DAEC; only subtype 2 is a true no-op.
    const bool has_table_target=(subtype!=2u);
    if(has_table_target && !world_user_data_address_) {
        last_error_.store(Error::NullWorldUserData,std::memory_order_relaxed);
        return Status::Rejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        constexpr std::uint64_t kAddressLimit=
            std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;
        std::uint32_t selected_target=0u;
        if(has_table_target) {
            // The callback sets r4 = queue.userData + 0x28. This points
            // directly at the pointer-table field dereferenced by each helper.
            const std::uint64_t table_field_address=
                std::uint64_t(world_user_data_address_)+0x28u;
            if(table_field_address+4u>kAddressLimit) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const auto table_field=address_space_.ResolveLocked(
                static_cast<std::uint32_t>(table_field_address),4u);
            if(table_field.size()!=4u) {
                last_error_.store(Error::UnmappedWorldUserData,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const std::uint32_t table_base=ReadBe32(table_field,0u);
            if(!table_base) {
                last_error_.store(Error::NullPointerTable,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const std::uint16_t table_index=ReadBe16(input,2u);
            const std::uint64_t entry_address=
                std::uint64_t(table_base)+std::uint64_t(table_index)*4u;
            if(entry_address+4u>kAddressLimit) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const auto entry=address_space_.ResolveLocked(
                static_cast<std::uint32_t>(entry_address),4u);
            if(entry.size()!=4u) {
                last_error_.store(Error::UnmappedPointerTableEntry,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            selected_target=ReadBe32(entry,0u);
        }

        // Resolve every potentially dereferenced guest pointer before changing
        // either record. This preserves atomic failure semantics for the host.
        std::span<std::byte> linked_word{};
        std::span<std::byte> linked_flag{};
        std::span<std::byte> linked_next{};
        std::uint32_t linked_pointer=0u;
        std::uint32_t linked_value=0u;
        std::uint32_t linked_next_value=0u;
        std::uint8_t linked_flag_value=0u;

        if(subtype==4u || subtype==10u) {
            linked_pointer=ReadBe32(input,0x10u);
            if(!linked_pointer) {
                last_error_.store(Error::NullLinkedCounter,std::memory_order_relaxed);
                return Status::Rejected;
            }
            linked_word=address_space_.ResolveLocked(linked_pointer,4u);
            if(linked_word.size()!=4u) {
                last_error_.store(Error::UnmappedLinkedCounter,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            linked_value=ReadBe32(linked_word,0u);
        } else if(subtype==8u) {
            linked_pointer=ReadBe32(input,0x1Cu);
            if(!linked_pointer) {
                last_error_.store(Error::NullLinkedNode,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const std::uint64_t flag_address=std::uint64_t(linked_pointer)+0x1Cu;
            if(flag_address+1u>kAddressLimit) {
                last_error_.store(Error::AddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            linked_flag=address_space_.ResolveLocked(
                static_cast<std::uint32_t>(flag_address),1u);
            if(linked_flag.size()!=1u) {
                last_error_.store(Error::UnmappedLinkedNodeFlag,
                                  std::memory_order_relaxed);
                return Status::Rejected;
            }
            linked_flag_value=std::to_integer<std::uint8_t>(linked_flag[0]);
            if(linked_flag_value==0u) {
                linked_next=address_space_.ResolveLocked(linked_pointer,4u);
                if(linked_next.size()!=4u) {
                    last_error_.store(Error::UnmappedLinkedNodeNext,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }
                linked_next_value=ReadBe32(linked_next,0u);
            }
        }

        job_out=job_in;
        if(has_table_target)
            WriteBe32(job_out.data,4u,selected_target);

        switch(subtype) {
        case 2u:
            // Selector 2 is the common no-op return.
            return Status::PopCurrentEntry;

        case 3u:
        case 6u:
        case 14u:
            // The shared 0x8253DAEC helper copies 16 doublewords from
            // job_in to job_out, then resolves the selected pointer-table
            // target and stores it at output+4. The copy above is byte-exact.
            return Status::PopCurrentEntry;

        case 5u:
            // 0x8253DB10 only resolves the selected worker target to out+4.
            return Status::PopCurrentEntry;

        case 4u:
        case 10u:
            if(linked_value==0u)return Status::PopCurrentEntry;
            WriteBe32(job_in.data,0x10u,linked_value);
            return Status::KeepRemainder;

        case 7u:
        case 9u: {
            const std::uint32_t cursor=ReadBe32(input,0x10u);
            const std::uint32_t end=ReadBe32(input,0x14u);
            const std::uint32_t next_cursor=cursor+0x4000u;
            if(next_cursor>=end)return Status::PopCurrentEntry;
            WriteBe32(job_in.data,0x10u,next_cursor);
            WriteBe32(job_out.data,0x14u,next_cursor);
            return Status::KeepRemainder;
        }

        case 8u:
            if(linked_flag_value!=0u)return Status::PopCurrentEntry;
            WriteBe32(job_in.data,0x1Cu,linked_next_value);
            return Status::KeepRemainder;

        case 11u: {
            const std::uint16_t count=ReadBe16(input,0x24u);
            if(count<=0x80u)return Status::PopCurrentEntry;
            const std::uint16_t first=ReadBe16(input,0x26u);
            WriteBe16(job_in.data,0x26u,static_cast<std::uint16_t>(
                std::uint32_t(first)+0x80u));
            WriteBe16(job_in.data,0x24u,static_cast<std::uint16_t>(
                std::uint32_t(count)-0x80u));
            WriteBe16(job_out.data,0x24u,0x80u);
            return Status::KeepRemainder;
        }

        case 13u: {
            const std::uint32_t count_bits=ReadBe32(input,0x18u);
            if(std::bit_cast<std::int32_t>(count_bits)<=4)
                return Status::PopCurrentEntry;
            const std::uint32_t cursor=ReadBe32(input,0x10u);
            const std::uint32_t end=ReadBe32(input,0x14u);
            WriteBe32(job_in.data,0x18u,count_bits-4u);
            WriteBe32(job_in.data,0x10u,cursor+1u);
            WriteBe32(job_in.data,0x14u,end+4u);
            WriteBe32(job_out.data,0x18u,4u);
            WriteBe32(job_out.data,0x20u,0x200u);
            return Status::KeepRemainder;
        }

        default:
            last_error_.store(Error::UnsupportedSubtype,std::memory_order_relaxed);
            return Status::Rejected;
        }
    } catch(...) {
        last_error_.store(Error::UnmappedPointerTableEntry,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }
}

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

NativeHavokJobQueue::JobCreationStatus
NativeHavokJobPopDispatcher::FinishCallback(
    void* context,const NativeHavokJobQueue::DynamicDataView& view,
    std::span<const std::byte> completion_input,
    NativeHavokJobQueue::JobQueueEntryBatch& created_jobs) noexcept {
    (void)view;
    if(!context) {
        created_jobs={};
        return NativeHavokJobQueue::JobCreationStatus::JobRejected;
    }
    return static_cast<NativeHavokJobPopDispatcher*>(context)->ProcessFinish(
        completion_input,created_jobs);
}

NativeHavokJobQueue::JobCreationStatus
NativeHavokJobPopDispatcher::ProcessFinish(
    std::span<const std::byte> completion_input,
    NativeHavokJobQueue::JobQueueEntryBatch& created_jobs) noexcept {
    return finish_dispatcher_.Process(completion_input,created_jobs);
}

NativeHavokJobQueue::PopResult NativeHavokJobPopDispatcher::Callback(
    void* context,const NativeHavokJobQueue::DynamicDataView& view,
    NativeHavokJobQueue::JobQueueEntry& job_in,
    NativeHavokJobQueue::JobQueueEntry& job_out) noexcept {
    (void)view;
    if(!context)return NativeHavokJobQueue::PopResult::RejectQueueEntry;
    return static_cast<NativeHavokJobPopDispatcher*>(context)->Process(job_in,job_out);
}

NativeHavokJobQueue::PopResult NativeHavokJobPopDispatcher::Process(
    NativeHavokJobQueue::JobQueueEntry& job_in,
    NativeHavokJobQueue::JobQueueEntry& job_out) noexcept {
    using PopResult=NativeHavokJobQueue::PopResult;
    last_error_.store(NativeHavokJobPopDispatcherError::None,
                      std::memory_order_relaxed);
    last_rejected_subtype_.store(0xFFFFu,std::memory_order_relaxed);
    last_selector_error_code_.store(0u,std::memory_order_relaxed);
    const std::span<const std::byte> record(job_in.data);
    const std::uint16_t subtype=ReadBe16(record,0u);

    if(subtype==0u) {
        const auto status=selector0_.Process(job_in,job_out);
        if(status==NativeHavokJobPopSelector0Status::PopCurrentEntry)
            return PopResult::PopQueueEntry;
        if(status==NativeHavokJobPopSelector0Status::KeepRemainder)
            return PopResult::DoNotPopQueueEntry;
        last_error_.store(NativeHavokJobPopDispatcherError::Selector0Rejected,
                          std::memory_order_relaxed);
        last_rejected_subtype_.store(subtype,std::memory_order_relaxed);
        last_selector_error_code_.store(
            static_cast<std::uint8_t>(selector0_.LastError()),
            std::memory_order_relaxed);
        return PopResult::RejectQueueEntry;
    }
    if(subtype==1u) {
        const auto status=selector1_.Process(job_in,job_out);
        if(status==NativeHavokJobPopSelector1Status::PopCurrentEntry)
            return PopResult::PopQueueEntry;
        if(status==NativeHavokJobPopSelector1Status::KeepRemainder)
            return PopResult::DoNotPopQueueEntry;
        last_error_.store(NativeHavokJobPopDispatcherError::Selector1Rejected,
                          std::memory_order_relaxed);
        last_rejected_subtype_.store(subtype,std::memory_order_relaxed);
        last_selector_error_code_.store(
            static_cast<std::uint8_t>(selector1_.LastError()),
            std::memory_order_relaxed);
        return PopResult::RejectQueueEntry;
    }
    if(subtype==12u) {
        const auto status=selector12_.Process(job_in,job_out);
        if(status==NativeHavokJobPopSelector12FallbackStatus::PopCurrentEntry)
            return PopResult::PopQueueEntry;
        if(status==NativeHavokJobPopSelector12FallbackStatus::KeepRemainder)
            return PopResult::DoNotPopQueueEntry;
        last_error_.store(NativeHavokJobPopDispatcherError::Selector12Rejected,
                          std::memory_order_relaxed);
        last_rejected_subtype_.store(subtype,std::memory_order_relaxed);
        last_selector_error_code_.store(
            static_cast<std::uint8_t>(selector12_.LastError()),
            std::memory_order_relaxed);
        return PopResult::RejectQueueEntry;
    }
    if((subtype>=2u && subtype<=11u) || subtype==13u || subtype==14u) {
        const auto status=simple_.Process(job_in,job_out);
        if(status==NativeHavokJobPopSimpleSelectorsStatus::PopCurrentEntry)
            return PopResult::PopQueueEntry;
        if(status==NativeHavokJobPopSimpleSelectorsStatus::KeepRemainder)
            return PopResult::DoNotPopQueueEntry;
        last_error_.store(NativeHavokJobPopDispatcherError::SimpleSelectorRejected,
                          std::memory_order_relaxed);
        last_rejected_subtype_.store(subtype,std::memory_order_relaxed);
        last_selector_error_code_.store(
            static_cast<std::uint8_t>(simple_.LastError()),
            std::memory_order_relaxed);
        return PopResult::RejectQueueEntry;
    }

    last_error_.store(NativeHavokJobPopDispatcherError::UnsupportedSubtype,
                      std::memory_order_relaxed);
    last_rejected_subtype_.store(subtype,std::memory_order_relaxed);
    return PopResult::RejectQueueEntry;
}

NativeHavokBuildAccumulatorsJobStatus
NativeHavokBuildAccumulatorsJob::Process(
    std::span<const std::byte> job_record) noexcept {
    using Status=NativeHavokBuildAccumulatorsJobStatus;
    using Error=NativeHavokBuildAccumulatorsJobError;
    last_error_.store(Error::None,std::memory_order_relaxed);

    if(job_record.size()!=NativeHavokJobQueue::kJobEntryBytes) {
        last_error_.store(Error::InvalidJobRecord,std::memory_order_relaxed);
        return Status::Rejected;
    }

    // CP337: the selector-1 callback reads these exact job-relative fields.
    const std::uint16_t first_entity_index=ReadBe16(job_record,0x14u);
    const std::uint16_t entity_count=ReadBe16(job_record,0x16u);
    const std::uint32_t task_header_address=ReadBe32(job_record,0x08u);
    const std::uint32_t entity_array_address=ReadBe32(job_record,0x10u);
    if(!task_header_address) {
        last_error_.store(Error::NullTaskHeader,std::memory_order_relaxed);
        return Status::Rejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        constexpr std::uint64_t kAddressLimit=
            std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;

        // The USA wrapper dereferences taskHeader+0x30 before calling the
        // helper, even for a zero-count job.
        const std::uint64_t accumulator_field_address=
            std::uint64_t(task_header_address)+0x30u;
        if(accumulator_field_address+4u>kAddressLimit) {
            last_error_.store(Error::UnmappedTaskHeader,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto accumulator_field=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(accumulator_field_address),4u);
        if(accumulator_field.size()!=4u) {
            last_error_.store(Error::UnmappedTaskHeader,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint32_t accumulator_base=ReadBe32(accumulator_field,0u);
        if(entity_count==0u)return Status::NoOperation;

        if(!entity_array_address) {
            last_error_.store(Error::NullEntityArray,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint64_t entity_array_start=
            std::uint64_t(entity_array_address)+
            std::uint64_t(first_entity_index)*4u;
        const std::uint64_t entity_array_bytes=
            std::uint64_t(entity_count)*4u;
        if(entity_array_start+entity_array_bytes>kAddressLimit) {
            last_error_.store(Error::UnmappedEntityArray,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto entity_records=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(entity_array_start),
            static_cast<std::size_t>(entity_array_bytes));
        if(entity_records.size()!=entity_array_bytes) {
            last_error_.store(Error::UnmappedEntityArray,std::memory_order_relaxed);
            return Status::Rejected;
        }

        const std::size_t count=entity_count;
        std::vector<native::RigidMotion> motion_storage(count);
        std::vector<native::RigidMotion*> motion_pointers(count,nullptr);
        std::vector<std::span<std::byte>> motion_regions(count);
        std::vector<std::span<std::byte>> output_regions(count);
        std::vector<native::VelocityAccumulator> accumulators(count);
        std::vector<std::uint32_t> motion_addresses(count,0u);
        std::vector<std::size_t> motion_owners(count,0u);
        std::vector<std::uint8_t> motion_types(count,0u);
        bool has_processed_motion=false;

        for(std::size_t i=0;i<count;++i) {
            const std::uint32_t entity_address=ReadBe32(entity_records,i*4u);
            if(!entity_address) {
                last_error_.store(Error::NullEntityPointer,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const std::uint64_t motion_address64=
                std::uint64_t(entity_address)+0xD0u;
            if(motion_address64+9u>kAddressLimit) {
                last_error_.store(Error::MotionAddressWrap,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const auto type_field=address_space_.ResolveLocked(
                static_cast<std::uint32_t>(motion_address64+8u),1u);
            if(type_field.size()!=1u) {
                last_error_.store(Error::UnmappedMotionType,std::memory_order_relaxed);
                return Status::Rejected;
            }
            const std::uint8_t type=std::to_integer<std::uint8_t>(type_field[0]);
            motion_types[i]=type;
            motion_addresses[i]=static_cast<std::uint32_t>(motion_address64);

            std::size_t owner=i;
            for(std::size_t previous=0;previous<i;++previous) {
                if(motion_addresses[previous]==motion_addresses[i]) {
                    owner=motion_owners[previous];
                    break;
                }
            }
            motion_owners[i]=owner;
            if(owner!=i) {
                // Preserve PPC reverse-loop alias semantics if two entity
                // entries resolve to the same shared motion object.
                motion_pointers[i]=&motion_storage[owner];
                motion_regions[i]=motion_regions[owner];
            } else {
                motion_storage[i].type=static_cast<native::MotionType>(type);
                motion_pointers[i]=&motion_storage[i];
                if(IsProcessedMotionType(type)) {
                    if(motion_address64+0xF0u>kAddressLimit) {
                        last_error_.store(Error::MotionAddressWrap,std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                    motion_regions[i]=address_space_.ResolveLocked(
                        motion_addresses[i],0xF0u);
                    if(motion_regions[i].size()!=0xF0u) {
                        last_error_.store(Error::UnmappedMotionState,std::memory_order_relaxed);
                        return Status::Rejected;
                    }
                    motion_storage[i]=ReadNativeRigidMotion(
                        std::span<const std::byte>(motion_regions[i]),type);
                    has_processed_motion=true;
                }
            }

            if(IsProcessedMotionType(type)) {
                if(!accumulator_base) {
                    last_error_.store(Error::NullAccumulatorBase,std::memory_order_relaxed);
                    return Status::Rejected;
                }
                const std::uint64_t slot_index=
                    std::uint64_t(first_entity_index)+1u+i;
                const std::uint64_t output_address64=
                    std::uint64_t(accumulator_base)+slot_index*0x80u;
                if(output_address64+0x80u>kAddressLimit) {
                    last_error_.store(Error::AccumulatorAddressWrap,std::memory_order_relaxed);
                    return Status::Rejected;
                }
                output_regions[i]=address_space_.ResolveLocked(
                    static_cast<std::uint32_t>(output_address64),0x80u);
                if(output_regions[i].size()!=0x80u) {
                    last_error_.store(Error::UnmappedAccumulatorSlot,
                                      std::memory_order_relaxed);
                    return Status::Rejected;
                }
            }
        }

        if(!has_processed_motion)return Status::NoOperation;
        if(!worker_context_address_) {
            last_error_.store(Error::NullWorkerContext,std::memory_order_relaxed);
            return Status::Rejected;
        }
        const std::uint64_t step_info_address64=
            std::uint64_t(worker_context_address_)+0x60u;
        if(step_info_address64+12u>kAddressLimit) {
            last_error_.store(Error::WorkerContextAddressWrap,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }
        const auto step_info_bytes=address_space_.ResolveLocked(
            static_cast<std::uint32_t>(step_info_address64),12u);
        if(step_info_bytes.size()!=12u) {
            last_error_.store(Error::UnmappedStepInfo,std::memory_order_relaxed);
            return Status::Rejected;
        }
        native::StepInfo step{};
        step.start_time=ReadBeFloat(step_info_bytes,0u);
        step.delta_time=ReadBeFloat(step_info_bytes,8u);

        const auto build_status=native::BuildAccumulators(
            motion_pointers,accumulators,step);
        if(build_status!=native::BuildAccumulatorStatus::Completed) {
            last_error_.store(Error::BuildAccumulatorFailed,
                              std::memory_order_relaxed);
            return Status::Rejected;
        }

        // Commit only the fields written by the USA helper. Motion velocity
        // writes are limited to motion types whose PPC arms apply damping.
        // Duplicate motion pointers share one host object and are committed once.
        for(std::size_t i=0;i<count;++i) {
            if(motion_owners[i]!=i || !IsDampedMotionType(motion_types[i]))
                continue;
            WriteBeVector4(motion_regions[i],0xD0u,motion_storage[i].linear_velocity);
            WriteBeVector4(motion_regions[i],0xE0u,motion_storage[i].angular_velocity);
        }
        for(std::size_t i=0;i<count;++i) {
            if(!IsProcessedMotionType(motion_types[i]))continue;
            WriteNativeAccumulator(output_regions[i],accumulators[i],
                                   IsDampedMotionType(motion_types[i]));
        }
        return Status::Processed;
    } catch(...) {
        last_error_.store(Error::BuildAccumulatorFailed,std::memory_order_relaxed);
        return Status::Rejected;
    }
}


NativeHavokCpuTaskDispatchStatus
NativeHavokCpuTaskDispatcher::PrepareAndProcess(
    std::uint32_t destination_context_address,
    std::uint32_t worker_context_address,
    std::uint32_t parent_context_address,
    std::uint32_t worker_selector,
    std::span<const std::byte> job_record) noexcept {
    using Status=NativeHavokCpuTaskDispatchStatus;
    using Error=NativeHavokCpuTaskDispatchError;
    // Reject malformed records before creating or mutating a worker context.
    if(job_record.size()!=NativeHavokJobQueue::kJobEntryBytes)
        return Process(0u,job_record);

    if(worker_selector>=NativeHavokJobQueue::kWorkerSelectorCount) {
        last_error_.store(Error::InvalidWorkerSelector,std::memory_order_relaxed);
        last_task_subtype_.store(0xFFFFu,std::memory_order_relaxed);
        return Status::Rejected;
    }
    const std::uint16_t subtype=ReadBe16(job_record,0u);
    // The original worker calls 0x8253DD20 before reading the task subtype. Keep
    // that side effect when the context can be built; if allocation/build
    // fails, the worker still reaches the body-free fallback for selector 2
    // and every out-of-range selector (>14), with r31 equal to zero.
    const auto built=context_builder_.Build(
        destination_context_address,worker_context_address,
        parent_context_address,worker_selector);
    if(built!=NativeHavokWorkerTaskContextStatus::Built) {
        if(subtype==2u || subtype>14u)
            return Process(0u,job_record);
        last_error_.store(Error::WorkerContextBuildRejected,
                          std::memory_order_relaxed);
        last_task_subtype_.store(0xFFFFu,std::memory_order_relaxed);
        last_build_error_.store(NativeHavokBuildAccumulatorsJobError::None,
                                std::memory_order_relaxed);
        last_selector7_error_.store(NativeHavokJobPopSelector7Error::None,
                                    std::memory_order_relaxed);
        return Status::Rejected;
    }
    // The USA worker calls 0x8253DD20 immediately before the task switch.
    // Do not enter a task body until that complete context has been published.
    return Process(destination_context_address,job_record);
}

NativeHavokCpuTaskDispatchStatus NativeHavokCpuTaskDispatcher::Callback(
    void* context,std::uint32_t task_context_address,
    std::span<const std::byte> job_record) noexcept {
    if(!context)return NativeHavokCpuTaskDispatchStatus::Rejected;
    return static_cast<NativeHavokCpuTaskDispatcher*>(context)->Process(
        task_context_address,job_record);
}

NativeHavokCpuTaskDispatchStatus NativeHavokCpuTaskDispatcher::Process(
    std::uint32_t task_context_address,
    std::span<const std::byte> job_record) noexcept {
    using Status=NativeHavokCpuTaskDispatchStatus;
    using Error=NativeHavokCpuTaskDispatchError;
    last_error_.store(Error::None,std::memory_order_relaxed);
    last_task_subtype_.store(0xFFFFu,std::memory_order_relaxed);
    last_build_error_.store(NativeHavokBuildAccumulatorsJobError::None,
                            std::memory_order_relaxed);
    last_selector7_error_.store(NativeHavokJobPopSelector7Error::None,
                                std::memory_order_relaxed);
    last_solver_export_error_.store(NativeHavokSolverExportError::None,
                                    std::memory_order_relaxed);

    if(job_record.size()!=NativeHavokJobQueue::kJobEntryBytes) {
        last_error_.store(Error::InvalidJobRecord,std::memory_order_relaxed);
        return Status::Rejected;
    }
    const std::uint16_t subtype=ReadBe16(job_record,0u);
    last_task_subtype_.store(subtype,std::memory_order_relaxed);
    if(subtype==2u || subtype>14u) {
        // USA selector 2 has no direct task body, and selectors >14 fail
        // the unsigned range check at 0x82530A2C. Both enter 0x82530BD8
        // with r30 still zero and return to the selector load at 0x82530A28.
        // Report one body-free retry iteration; this is not task completion.
        return Status::NoOperation;
    }
    if(!task_context_address) {
        last_error_.store(Error::NullTaskContext,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(subtype==7u) {
        // Callback 0x8253AA70 passes its r28 prepared-context object to the
        // 0x829161F0 helper through *(r28)+0x1A0. The native selector resolves
        // that same object and applies the helper's +0x1B0 constant offsets.
        NativeHavokJobPopSelector7 selector7(address_space_,task_context_address);
        const auto result=selector7.Process(job_record);
        last_selector7_error_.store(selector7.LastError(),
                                     std::memory_order_relaxed);
        if(result==NativeHavokJobPopSelector7Status::Processed)
            return Status::Processed;
        if(result==NativeHavokJobPopSelector7Status::NoOperation)
            return Status::NoOperation;
        last_error_.store(Error::Selector7Rejected,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(subtype==10u) {
        // USA worker selector 10 calls 0x8292E0C0 through the
        // 0x8253AD40 body. This native adapter currently accepts only the
        // source-verified header/goto/result-shift controls and 1D-bilateral
        // result rows; unsupported schema types fail closed.
        NativeHavokSolverExportJob export_job(address_space_);
        const auto result=export_job.Process(task_context_address,job_record);
        last_solver_export_error_.store(export_job.LastError(),
                                        std::memory_order_relaxed);
        if(result==NativeHavokSolverExportStatus::Processed)
            return Status::Processed;
        last_error_.store(Error::SolverExportRejected,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(subtype!=1u) {
        last_error_.store(Error::UnsupportedTaskSubtype,std::memory_order_relaxed);
        return Status::Rejected;
    }

    NativeHavokBuildAccumulatorsJob build_job(address_space_,task_context_address);
    const auto result=build_job.Process(job_record);
    last_build_error_.store(build_job.LastError(),std::memory_order_relaxed);
    if(result==NativeHavokBuildAccumulatorsJobStatus::Processed)
        return Status::Processed;
    if(result==NativeHavokBuildAccumulatorsJobStatus::NoOperation)
        return Status::NoOperation;
    last_error_.store(Error::BuildAccumulatorsRejected,std::memory_order_relaxed);
    return Status::Rejected;
}

} // namespace hulk::eor::havok
