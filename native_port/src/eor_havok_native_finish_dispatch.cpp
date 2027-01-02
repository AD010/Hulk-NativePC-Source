#include "eor_havok_native_finish_dispatch.h"

#include <algorithm>
#include <bit>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace hulk::eor::havok {
namespace {

std::uint16_t ReadBe16(std::span<const std::byte> bytes,std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        (std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset]))<<8u) |
        std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset+1u])));
}

std::uint32_t ReadBe32(std::span<const std::byte> bytes,std::size_t offset) noexcept {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset]))<<24u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u]))<<16u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u]))<<8u) |
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}

void WriteBe16(std::span<std::byte> bytes,std::uint16_t value) noexcept {
    bytes[0]=std::byte((value>>8u)&0xffu);
    bytes[1]=std::byte(value&0xffu);
}
void CopyCompletionHeader(std::span<const std::byte> input,
                          std::span<std::byte> output,
                          std::uint16_t new_tag) noexcept {
    WriteBe16(output,new_tag);
    output[2]=input[2];
    output[3]=input[3];
    for(std::size_t i=0;i<4u;++i)output[4u+i]=input[4u+i];
    for(std::size_t i=0;i<4u;++i)output[8u+i]=input[8u+i];
}

void WriteBe32(std::span<std::byte> bytes,std::uint32_t value) noexcept {
    bytes[0]=std::byte((value>>24u)&0xffu);
    bytes[1]=std::byte((value>>16u)&0xffu);
    bytes[2]=std::byte((value>>8u)&0xffu);
    bytes[3]=std::byte(value&0xffu);
}

} // namespace

void NativeHavokCompletionAddressSpace::Register(
    std::uint32_t address,std::span<std::byte> bytes) {
    if(!address || bytes.empty())
        throw std::invalid_argument("Havok completion mapping needs a nonzero USA address and nonempty storage");
    const std::uint64_t end=std::uint64_t(address)+bytes.size();
    if(end>(std::uint64_t(std::numeric_limits<std::uint32_t>::max())+1u))
        throw std::invalid_argument("Havok completion mapping wraps the 32-bit USA address space");

    std::lock_guard lock(mutex_);
    const auto next=regions_.lower_bound(address);
    if(next!=regions_.end() && std::uint64_t(next->first)<end)
        throw std::invalid_argument("Havok completion mapping overlaps the next registered region");
    if(next!=regions_.begin()) {
        const auto previous=std::prev(next);
        const std::uint64_t previous_end=
            std::uint64_t(previous->first)+previous->second.size();
        if(previous_end>address)
            throw std::invalid_argument("Havok completion mapping overlaps a registered region");
    }
    if(!regions_.emplace(address,bytes).second)
        throw std::invalid_argument("Havok completion USA address is already registered");
}

void NativeHavokCompletionAddressSpace::Unregister(std::uint32_t address) {
    std::lock_guard lock(mutex_);
    if(regions_.erase(address)==0u)
        throw std::out_of_range("Havok completion USA address is not registered");
}

std::size_t NativeHavokCompletionAddressSpace::RegionCount() const noexcept {
    std::lock_guard lock(mutex_);
    return regions_.size();
}

std::span<std::byte> NativeHavokCompletionAddressSpace::ResolveLocked(
    std::uint32_t address,std::size_t byte_count) noexcept {
    if(!address || byte_count==0u)return {};
    const auto next=regions_.upper_bound(address);
    if(next==regions_.begin())return {};
    const auto region=std::prev(next);
    const std::uint64_t offset=std::uint64_t(address)-region->first;
    if(offset>region->second.size() ||
       byte_count>region->second.size()-static_cast<std::size_t>(offset))
        return {};
    return region->second.subspan(static_cast<std::size_t>(offset),byte_count);
}

NativeHavokJobQueue::JobCreationStatus
NativeHavokFinishDispatcher::QueueCallback(
    void* context,const NativeHavokJobQueue::DynamicDataView&,
    std::span<const std::byte> input,
    NativeHavokJobQueue::JobQueueEntryBatch& created) noexcept {
    if(!context) {
        created={};
        return NativeHavokJobQueue::JobCreationStatus::JobRejected;
    }
    return static_cast<NativeHavokFinishDispatcher*>(context)->Process(input,created);
}

NativeHavokJobQueue::JobCreationStatus NativeHavokFinishDispatcher::Process(
    std::span<const std::byte> input,
    NativeHavokJobQueue::JobQueueEntryBatch& created) noexcept {
    using Status=NativeHavokJobQueue::JobCreationStatus;
    created={};
    last_error_.store(NativeHavokFinishDispatchError::None,std::memory_order_relaxed);

    if(input.size()<2u) {
        last_error_.store(NativeHavokFinishDispatchError::InvalidRecord,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }

    // CP401 corrects the XEX address view: the Basic basefile is already laid
    // out at LoadAddress, so guest bytes are basefile[VA - LoadAddress]. The
    // historical CP341/342/343 body at 0x8253DF88 and table at 0x8253DFDC
    // therefore remain valid byte-window leads; CP398/399 retracted them only
    // after applying a second, conventional PE PointerToRawData remap.
    // This host dispatcher is still NOT admitted as the original FinishJobFunc:
    // callback ABI, state ownership/layout, all side effects and transitive
    // task behavior require fresh caller/dataflow validation before gameplay.
    const std::uint16_t tag=ReadBe16(input,0u);
    // USA dispatch subtracts one from the 16-bit tag and indexes a
    // 13-entry table. Tags 1..13 are the only switch arms; tag 0, tag 12
    // and tags >=14 take the shared r3=1 no-output return. Tag 13 emits
    // tag 14 as its terminal continuation, so rejecting tag 14 here would
    // break a source-valid worker completion chain.
    if(tag==0u || tag==12u || tag>=14u)
        return Status::NoJobCreated;
    // CP341's subtype-0 INTEGRATE worker passes a 12-byte tag-2 descriptor
    // through r5. All other translated completion tags use the full 0x80-byte
    // record. Accept only this exact tag/length pair; do not admit truncations.
    const bool integrate_descriptor = tag==2u &&
        input.size()==NativeHavokJobQueue::kIntegrateCompletionDescriptorBytes;
    if(input.size()!=NativeHavokJobQueue::kJobEntryBytes && !integrate_descriptor) {
        last_error_.store(NativeHavokFinishDispatchError::InvalidRecord,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }

    // CP356: all three translated record types carry a 32-bit USA state
    // address at input+0x08. It is resolved only through the explicit host
    // address map; no guest pointer is converted directly to a host pointer.
    const std::uint32_t state_address=ReadBe32(input,8u);
    if(tag!=13u && !state_address) {
        last_error_.store(NativeHavokFinishDispatchError::NullStateAddress,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        if(tag==1u || tag==2u) {
            // CP356 tags 1/2 share the same counter transition. On zero,
            // a signed-positive state+0x74 emits tag 3. Otherwise the source
            // enters the shared tag4 helper at its interior entry and rewrites
            // the current input record in place. The host callback owns a copy
            // of the 128-byte record in its output batch; it never writes to
            // the const worker completion span.
            auto counter=address_space_.ResolveLocked(state_address,4u);
            if(counter.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t remaining=ReadBe32(counter,0u)-1u;
            if(remaining!=0u) {
                WriteBe32(counter,remaining);
                return Status::NoJobCreated;
            }
            // The source does not read state+0x4C/+0x68/+0x74 until the
            // counter reaches zero. Resolve the complete terminal footprint
            // before committing any state write.
            auto state=address_space_.ResolveLocked(state_address,0x78u);
            if(state.size()!=0x78u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            WriteBe32(state,remaining);

            const std::int32_t dispatch_count=std::bit_cast<std::int32_t>(
                ReadBe32(state,0x74u));
            auto& entry=created.entries[0];
            entry.queue_index=0u;
            entry.job_priority=static_cast<std::uint32_t>(
                NativeHavokJobQueue::JobPriority::High);
            auto output=std::span<std::byte>(entry.job.data);
            if(dispatch_count>0) {
                CopyCompletionHeader(input,output,3u);
            } else {
                // This is the tag-1/tag-2 in-place entry 0x8253DB8C path:
                // preserve the rest of the opaque 0x80-byte job record and
                // rewrite only the source-verified fields.
                std::copy(input.begin(),input.end(),output.begin());
                WriteBe16(output,4u);
                WriteBe32(output.subspan(0x10u,4u),ReadBe32(state,0x68u));
                WriteBe32(output.subspan(0x14u,4u),ReadBe32(state,0x4cu));
                output[0x18u]=state[0x58u];
                WriteBe32(state,ReadBe32(state,0x6cu));
            }
            created.count=1u;
            return Status::JobCreated;
        }

        if(tag==4u) {
            // CP356/CP343 plus CP358 PPC replay: decrement state+0 first.
            // On completion, state byte +0x58 selects tag 6 (nonzero) or
            // tag 7 (zero). A nonzero state byte +0x1D also pushes an inline
            // tag-5 record to ring 0 before the primary tag-6/tag-7 record.
            auto counter=address_space_.ResolveLocked(state_address,4u);
            if(counter.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t remaining=ReadBe32(counter,0u)-1u;
            if(remaining!=0u) {
                WriteBe32(counter,remaining);
                return Status::NoJobCreated;
            }
            // Terminal tag-4 execution reads +0x1D and +0x58. Validate that
            // exact owner span before publishing the counter's zero result.
            auto state=address_space_.ResolveLocked(state_address,0x59u);
            if(state.size()!=0x59u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            WriteBe32(state,remaining);

            const bool enqueue_tag5=
                std::to_integer<std::uint8_t>(state[0x1du])!=0u;
            const bool emit_tag6=
                std::to_integer<std::uint8_t>(state[0x58u])!=0u;
            std::uint32_t next_entry=0u;
            if(enqueue_tag5) {
                // USA 0x8253E1DC..0x8253E204 builds a 12-byte stack record
                // and calls 0x8253EEE0 with dynamic-data+0x0C (ring 0).
                // FinishJob tag 5 consumes only the source-proven +0x08
                // state handle and its +0x04 counter; remaining bytes are
                // opaque padding, zero-initialized by the native batch.
                auto& inline_entry=created.entries[next_entry++];
                inline_entry.queue_index=0u;
                inline_entry.job_priority=static_cast<std::uint32_t>(
                    NativeHavokJobQueue::JobPriority::High);
                std::span<std::byte> inline_record(inline_entry.job.data);
                CopyCompletionHeader(input,inline_record,5u);
            }

            auto& primary_entry=created.entries[next_entry++];
            primary_entry.queue_index=0u;
            primary_entry.job_priority=static_cast<std::uint32_t>(
                NativeHavokJobQueue::JobPriority::High);
            std::span<std::byte> primary(primary_entry.job.data);
            if(emit_tag6) {
                // Exact PPC arithmetic: +0x30/+0x3C/+0x40 each subtract
                // the base at state+0x14 before they are copied to the
                // primary tag-6 descriptor. The tag-6 path leaves state+0
                // at zero; only tag 7 reloads it from +0x38.
                const std::uint32_t base=ReadBe32(state,0x14u);
                CopyCompletionHeader(input,primary,6u);
                WriteBe32(primary.subspan(0x10u,4u),base);
                WriteBe32(primary.subspan(0x14u,4u),ReadBe32(state,0x18u));
                WriteBe32(primary.subspan(0x18u,4u),ReadBe32(state,0x30u)-base);
                WriteBe32(primary.subspan(0x1cu,4u),ReadBe32(state,0x3cu)-base);
                WriteBe32(primary.subspan(0x20u,4u),ReadBe32(state,0x40u)-base);
                WriteBe32(primary.subspan(0x24u,4u),ReadBe32(state,0x44u));
                WriteBe32(primary.subspan(0x28u,4u),ReadBe32(state,0x48u));
            } else {
                CopyCompletionHeader(input,primary,7u);
                WriteBe32(primary.subspan(0x10u,4u),ReadBe32(state,0x30u));
                WriteBe32(primary.subspan(0x14u,4u),ReadBe32(state,0x34u));
                WriteBe32(state,ReadBe16(state,0x38u));
            }
            created.count=next_entry;
            return Status::JobCreated;
        }

        if(tag==5u) {
            // CP356 tag 5: subtract the default amount 1 from the pointed
            // object's BE32 field +0x04. PPC dword arithmetic wraps modulo 2^32.
            if(state_address>(std::numeric_limits<std::uint32_t>::max)()-4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            auto counter=address_space_.ResolveLocked(state_address+4u,4u);
            if(counter.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            WriteBe32(counter,ReadBe32(counter,0u)-1u);
            return Status::NoJobCreated;
        }

        if(tag==6u) {
            // CP356: the shared callback prologue sets r6=1. The tag-6 arm
            // stores that byte at state+0x1C and returns without a new job.
            // Resolve the complete touched range before mutating anything.
            auto state=address_space_.ResolveLocked(state_address,0x20u);
            if(state.size()!=0x20u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            state[0x1Cu]=std::byte{1};
            return Status::NoJobCreated;
        }

        if(tag==13u) {
            // CP356 tag 13: the continuation counter lives at +0x04 of
            // the explicitly mapped object referenced by record +0x28.
            // A null pointer is the source's common no-output return.
            const std::uint32_t continuation_address=ReadBe32(input,0x28u);
            if(!continuation_address)return Status::NoJobCreated;
            if(continuation_address>(std::numeric_limits<std::uint32_t>::max)()-4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            auto counter=address_space_.ResolveLocked(continuation_address+4u,4u);
            if(counter.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t remaining=ReadBe32(counter,0u)-1u;
            WriteBe32(counter,remaining);
            if(remaining!=0u)return Status::NoJobCreated;

            auto& entry=created.entries[0];
            entry.queue_index=0u;
            entry.job_priority=static_cast<std::uint32_t>(
                NativeHavokJobQueue::JobPriority::High);
            std::span<std::byte> output(entry.job.data);
            CopyCompletionHeader(input,output,14u);
            WriteBe32(output.subspan(0x10u,4u),continuation_address);
            created.count=1u;
            return Status::JobCreated;
        }

        if(tag==3u) {
            // CP356 tag 3 enters the complete 0x8253DB88 helper: emit a tag-4
            // record at the ordinary output slot, copy state fields +0x68,
            // +0x4C and byte +0x58, then move state counter +0x6C to +0x00.
            auto state=address_space_.ResolveLocked(state_address,0x70u);
            if(state.size()!=0x70u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t copied_68=ReadBe32(state,0x68u);
            const std::uint32_t copied_4c=ReadBe32(state,0x4cu);
            const std::uint8_t copied_58=std::to_integer<std::uint8_t>(state[0x58u]);
            const std::uint32_t next_counter=ReadBe32(state,0x6cu);

            auto& entry=created.entries[0];
            entry.queue_index=0u;
            entry.job_priority=static_cast<std::uint32_t>(NativeHavokJobQueue::JobPriority::High);
            std::span<std::byte> output(entry.job.data);
            CopyCompletionHeader(input,output,4u);
            WriteBe32(output.subspan(0x10u,4u),copied_68);
            WriteBe32(output.subspan(0x14u,4u),copied_4c);
            output[0x18u]=std::byte(copied_58);
            WriteBe32(state,next_counter);
            created.count=1u;
            return Status::JobCreated;
        }

        if(tag==8u) {
            // CP359 bounded USA PPC replay: tag 8 advances one segment of a
            // source object. For nonzero object+0x1E, preserve the first 32
            // bytes of the input and attach object+0x20. Otherwise compare
            // input+0x18+1 with input+0x14 and either continue tag 8 or emit
            // the terminal tag-9 record.
            auto counter=address_space_.ResolveLocked(state_address,4u);
            if(counter.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t remaining=ReadBe32(counter,0u)-1u;
            if(remaining!=0u) {
                WriteBe32(counter,remaining);
                return Status::NoJobCreated;
            }
            // State+0x30/+0x34/+0x3A/+0x78/+0x7C are terminal-only reads.
            // Validate the full terminal state before touching the object map.
            auto state=address_space_.ResolveLocked(state_address,0x7eu);
            if(state.size()!=0x7eu) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }

            const std::uint32_t object_address=ReadBe32(input,0x1cu);
            if(!object_address) {
                last_error_.store(NativeHavokFinishDispatchError::NullStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            if(object_address>(std::numeric_limits<std::uint32_t>::max)()-0x20u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            // The dispatch key is only object+0x1E (two bytes). The +0x20
            // dword is touched only by the two non-terminal segment paths.
            auto object=address_space_.ResolveLocked(object_address,0x20u);
            if(object.size()!=0x20u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }

            const std::uint16_t object_segment=ReadBe16(object,0x1eu);
            const std::uint32_t next_index=ReadBe32(input,0x18u)+1u;
            const std::uint32_t end_index=ReadBe32(input,0x14u);
            const bool reads_object_tail=
                object_segment!=0u || next_index<end_index;
            if(reads_object_tail) {
                if(object_address>(std::numeric_limits<std::uint32_t>::max)()-0x24u) {
                    last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                      std::memory_order_relaxed);
                    return Status::JobRejected;
                }
                object=address_space_.ResolveLocked(object_address,0x24u);
                if(object.size()!=0x24u) {
                    last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                      std::memory_order_relaxed);
                    return Status::JobRejected;
                }
            }
            auto& entry=created.entries[0];
            entry.queue_index=0u;
            entry.job_priority=static_cast<std::uint32_t>(
                NativeHavokJobQueue::JobPriority::High);
            std::span<std::byte> output(entry.job.data);
            if(object_segment!=0u) {
                // Four source ld/std pairs copy exactly input[0..0x1f].
                std::copy_n(input.begin(),0x20u,output.begin());
                WriteBe32(output.subspan(0x1cu,4u),ReadBe32(object,0x20u));
                WriteBe32(state,object_segment);
            } else {
                if(next_index>=end_index) {
                    CopyCompletionHeader(input,output,9u);
                    WriteBe32(output.subspan(0x10u,4u),ReadBe32(state,0x30u));
                    WriteBe32(output.subspan(0x14u,4u),ReadBe32(state,0x34u));
                    WriteBe32(output.subspan(0x18u,4u),ReadBe32(input,0x10u));
                    WriteBe32(output.subspan(0x1cu,4u),0u);
                    WriteBe32(state,ReadBe16(state,0x3au));
                } else {
                    // Preserve the copied 32-byte input record; then advance
                    // the copied index and publish the next state segment.
                    std::copy_n(input.begin(),0x20u,output.begin());
                    WriteBe32(output.subspan(0x18u,4u),next_index);
                    WriteBe32(output.subspan(0x1cu,4u),ReadBe32(state,0x78u));
                    WriteBe32(state,ReadBe16(state,0x7cu));
                }
            }
            created.count=1u;
            return Status::JobCreated;
        }

        if(tag==9u) {
            // CP359 PPC replay: the input byte+0x1C selects the tag-8 normal
            // continuation or tag-11 alternate continuation. No pointer
            // traversal is performed in this callback arm.
            auto counter=address_space_.ResolveLocked(state_address,4u);
            if(counter.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t remaining=ReadBe32(counter,0u)-1u;
            if(remaining!=0u) {
                WriteBe32(counter,remaining);
                return Status::NoJobCreated;
            }
            auto state=address_space_.ResolveLocked(state_address,0x7eu);
            if(state.size()!=0x7eu) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }

            auto& entry=created.entries[0];
            entry.queue_index=0u;
            entry.job_priority=static_cast<std::uint32_t>(
                NativeHavokJobQueue::JobPriority::High);
            std::span<std::byte> output(entry.job.data);
            if(std::to_integer<std::uint8_t>(input[0x1cu])==0u) {
                CopyCompletionHeader(input,output,8u);
                WriteBe32(output.subspan(0x10u,4u),
                          ReadBe32(input,0x18u)+1u);
                WriteBe32(output.subspan(0x18u,4u),0u);
                WriteBe32(output.subspan(0x1cu,4u),ReadBe32(state,0x78u));
                WriteBe32(state,ReadBe16(state,0x7cu));
            } else {
                CopyCompletionHeader(input,output,11u);
                WriteBe32(output.subspan(0x10u,4u),ReadBe32(state,0x78u));
                WriteBe32(output.subspan(0x20u,4u),ReadBe32(state,0x14u));
                WriteBe16(output.subspan(0x24u,2u),ReadBe16(state,0x54u));
                WriteBe16(output.subspan(0x26u,2u),0u);
                WriteBe32(state,ReadBe32(state,0x6cu));
            }
            created.count=1u;
            return Status::JobCreated;
        }

        if(tag==10u) {
            // CP359 PPC replay: always traverse input+0x10 -> intermediate
            // +0x0C -> node. Link nonempty nodes at state+0x20; when the
            // work counter reaches zero, set state byte +0x1C to one.
            auto state=address_space_.ResolveLocked(state_address,0x24u);
            if(state.size()!=0x24u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t intermediate_address=ReadBe32(input,0x10u);
            if(!intermediate_address) {
                last_error_.store(NativeHavokFinishDispatchError::NullStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            if(intermediate_address>(std::numeric_limits<std::uint32_t>::max)()-0x10u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            auto intermediate=address_space_.ResolveLocked(
                intermediate_address+0x0cu,4u);
            if(intermediate.size()!=4u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::uint32_t node_address=ReadBe32(intermediate,0u);
            if(!node_address) {
                last_error_.store(NativeHavokFinishDispatchError::NullStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            if(node_address>(std::numeric_limits<std::uint32_t>::max)()-8u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            auto node=address_space_.ResolveLocked(node_address,8u);
            if(node.size()!=8u) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }

            const std::uint32_t node_first=ReadBe32(node,0u);
            const std::uint32_t prior_head=ReadBe32(state,0x20u);
            const std::uint32_t remaining=ReadBe32(state,0u)-1u;
            WriteBe32(state,remaining);
            if(node_first!=0u) {
                WriteBe32(node.subspan(4u,4u),prior_head);
                WriteBe32(state.subspan(0x20u,4u),node_address);
            }
            if(remaining==0u)
                state[0x1cu]=std::byte{1};
            return Status::NoJobCreated;
        }

        if(tag==11u) {
            // CP356: input+0x28 is compared as a signed dword against 5.
            // The source clears state+0x08 when the value is <=5 (not merely
            // when it differs from 5). Resolve all state fields first.
            auto state=address_space_.ResolveLocked(state_address,0x0Cu);
            if(state.size()!=0x0Cu) {
                last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                                  std::memory_order_relaxed);
                return Status::JobRejected;
            }
            const std::int32_t size_class=std::bit_cast<std::int32_t>(
                ReadBe32(input,0x28u));
            if(size_class<=5)
                WriteBe32(state.subspan(8u,4u),0u);

            // PPC computes ((u16(input+0x24)-1) >> 7) + 1 in a 32-bit
            // register. For positive lengths this is ceil(length/128).
            // Preserve the source's 32-bit unsigned wrap for length zero.
            const std::uint32_t byte_count=ReadBe16(input,0x24u);
            const std::uint32_t blocks=((byte_count-1u)>>7u)+1u;
            const std::uint32_t remaining=ReadBe32(state,4u)-blocks;
            WriteBe32(state.subspan(4u,4u),remaining);
            if(remaining!=0u)return Status::NoJobCreated;

            // This arm is the queue-1 exception in FinishJobFunc: r6 is
            // still the prologue constant 1, output+0 receives queue 1,
            // output+4 receives high/front priority 0, and job+0x10 stores
            // the same constant as a halfword. The emitted record is tag 12.
            auto& entry=created.entries[0];
            entry.queue_index=1u;
            entry.job_priority=static_cast<std::uint32_t>(
                NativeHavokJobQueue::JobPriority::High);
            std::span<std::byte> output(entry.job.data);
            CopyCompletionHeader(input,output,12u);
            WriteBe16(output.subspan(0x10u,2u),1u);
            created.count=1u;
            return Status::JobCreated;
        }

        // CP356 tag 7: decrement state+0. If work remains, publish no job.
        // At zero, emit tag 8 with state+0x78 at output+0x1C and reload the
        // state counter from the halfword at +0x7C.
        auto counter=address_space_.ResolveLocked(state_address,4u);
        if(counter.size()!=4u) {
            last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                              std::memory_order_relaxed);
            return Status::JobRejected;
        }
        const std::uint32_t remaining=ReadBe32(counter,0u)-1u;
        if(remaining!=0u) {
            WriteBe32(counter,remaining);
            return Status::NoJobCreated;
        }
        auto state=address_space_.ResolveLocked(state_address,0x7eu);
        if(state.size()!=0x7eu) {
            last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                              std::memory_order_relaxed);
            return Status::JobRejected;
        }
        const std::uint32_t next_counter=ReadBe16(state,0x7cu);
        const std::uint32_t continuation=ReadBe32(state,0x78u);
        auto& entry=created.entries[0];
        entry.queue_index=0u;
        entry.job_priority=static_cast<std::uint32_t>(NativeHavokJobQueue::JobPriority::High);
        std::span<std::byte> output(entry.job.data);
        CopyCompletionHeader(input,output,8u);
        WriteBe32(output.subspan(0x1cu,4u),continuation);
        WriteBe32(state,next_counter);
        created.count=1u;
        return Status::JobCreated;
    } catch(...) {
        last_error_.store(NativeHavokFinishDispatchError::UnmappedStateAddress,
                          std::memory_order_relaxed);
        return Status::JobRejected;
    }
}

} // namespace hulk::eor::havok
