#include "eor_havok_solver_export.h"

#include <bit>
#include <cfenv>
#include <cmath>
#include <limits>
#include <mutex>
#include <vector>

namespace hulk::eor::havok {
namespace {

constexpr std::uint64_t kAddressLimit=
    std::uint64_t((std::numeric_limits<std::uint32_t>::max)())+1u;
constexpr std::size_t kJobBytes=0x80u;
constexpr std::size_t kSolverInfoBytes=0x118u;
constexpr std::size_t kTaskBytes=0x14u;
constexpr std::size_t kAccumulatorBytes=0x80u;
constexpr std::size_t kSchemaUnitBytes=0x10u;
constexpr std::size_t kBilateralSchemaBytes=0x30u;
constexpr std::size_t kMaxSchemaRecords=4096u;

std::uint32_t ReadBe32(std::span<const std::byte> bytes,
                       std::size_t offset) noexcept {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset]))<<24u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u]))<<16u) |
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u]))<<8u) |
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}

std::uint16_t ReadBe16(std::span<const std::byte> bytes,
                       std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        (std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset]))<<8u) |
        std::uint16_t(std::to_integer<std::uint8_t>(bytes[offset+1u])));
}

float ReadBeFloat(std::span<const std::byte> bytes,
                  std::size_t offset) noexcept {
    return std::bit_cast<float>(ReadBe32(bytes,offset));
}

void WriteBe32(std::span<std::byte> bytes,std::size_t offset,
               std::uint32_t value) noexcept {
    bytes[offset]=std::byte((value>>24u)&0xFFu);
    bytes[offset+1u]=std::byte((value>>16u)&0xFFu);
    bytes[offset+2u]=std::byte((value>>8u)&0xFFu);
    bytes[offset+3u]=std::byte(value&0xFFu);
}

void WriteBeFloat(std::span<std::byte> bytes,std::size_t offset,
                  float value) noexcept {
    WriteBe32(bytes,offset,std::bit_cast<std::uint32_t>(value));
}

bool AddAddress(std::uint32_t base,std::uint64_t offset,
                std::size_t bytes,std::uint32_t& result) noexcept {
    const std::uint64_t address=std::uint64_t(base)+offset;
    if(!base || address>=kAddressLimit || address+bytes>kAddressLimit)
        return false;
    result=static_cast<std::uint32_t>(address);
    return true;
}

float RoundedAdd(float left,float right) noexcept {
    volatile float result=left+right;
    return static_cast<float>(result);
}

float RoundedSubtract(float left,float right) noexcept {
    volatile float result=left-right;
    return static_cast<float>(result);
}

float RoundedMultiply(float left,float right) noexcept {
    volatile float result=left*right;
    return static_cast<float>(result);
}

float RoundedFma(float left,float right,float addend) noexcept {
    volatile float result=std::fma(left,right,addend);
    return static_cast<float>(result);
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

struct PendingResult {
    std::uint32_t address=0;
    float impulse=0.0f;
    float internal=0.0f;
};

struct SolverStreamState {
    std::uint8_t result_stride=0;
    std::uint16_t body_a=0;
    std::uint16_t body_b=0;
    std::uint32_t results=0;
    std::uint32_t constraint=0;
};

} // namespace

NativeHavokSolverExportStatus NativeHavokSolverExportJob::Process(
    std::uint32_t prepared_context_address,
    std::span<const std::byte> job_record) noexcept {
    using Error=NativeHavokSolverExportError;
    using Status=NativeHavokSolverExportStatus;
    last_error_.store(Error::None,std::memory_order_relaxed);

    if(job_record.size()!=kJobBytes) {
        last_error_.store(Error::InvalidJobRecord,std::memory_order_relaxed);
        return Status::Rejected;
    }
    if(!prepared_context_address) {
        last_error_.store(Error::NullPreparedContext,std::memory_order_relaxed);
        return Status::Rejected;
    }

    NearestRoundingScope rounding;
    if(!rounding.Valid()) {
        last_error_.store(Error::FloatingPointEnvironmentFailure,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }

    try {
        std::lock_guard lock(address_space_.mutex_);
        const auto fail=[&](Error error) {
            last_error_.store(error,std::memory_order_relaxed);
            return Status::Rejected;
        };
        const auto prepared=address_space_.ResolveLocked(
            prepared_context_address,4u);
        if(prepared.size()!=4u)return fail(Error::UnmappedPreparedContext);
        const std::uint32_t context_root=ReadBe32(
            std::span<const std::byte>(prepared.data(),prepared.size()),0u);
        if(!context_root)return fail(Error::NullContextRoot);

        std::uint32_t solver_info_address=0;
        if(!AddAddress(context_root,0x1A0u,kSolverInfoBytes,
                       solver_info_address))
            return fail(Error::AddressWrap);
        const auto solver_info=address_space_.ResolveLocked(
            solver_info_address,kSolverInfoBytes);
        if(solver_info.size()!=kSolverInfoBytes)
            return fail(Error::UnmappedSolverInfo);
        const std::span<const std::byte> info(solver_info.data(),solver_info.size());

        const std::uint32_t task_address=ReadBe32(job_record,0x10u);
        if(!task_address)return fail(Error::NullTask);
        const auto task=address_space_.ResolveLocked(task_address,kTaskBytes);
        if(task.size()!=kTaskBytes)return fail(Error::UnmappedTask);
        const std::span<const std::byte> task_bytes(task.data(),task.size());

        const std::uint32_t accumulator_address=ReadBe32(task_bytes,0x08u);
        const std::uint32_t schema_address=ReadBe32(task_bytes,0x0Cu);
        const std::uint32_t temp_address=ReadBe32(task_bytes,0x10u);
        if(!accumulator_address)return fail(Error::NullAccumulatorArray);
        if(!schema_address)return fail(Error::NullSchemaStream);
        if(!temp_address)return fail(Error::NullSolverTemp);

        const auto initial_header=address_space_.ResolveLocked(
            schema_address,kSchemaUnitBytes);
        if(initial_header.size()!=kSchemaUnitBytes)
            return fail(Error::UnmappedSchemaStream);
        const std::span<const std::byte> first_header(
            initial_header.data(),initial_header.size());
        SolverStreamState stream{};
        stream.result_stride=std::to_integer<std::uint8_t>(first_header[1]);
        stream.body_a=ReadBe16(first_header,4u);
        stream.body_b=ReadBe16(first_header,6u);
        stream.results=ReadBe32(first_header,8u);
        stream.constraint=ReadBe32(first_header,0x0Cu);
        if(stream.results && stream.result_stride<8u)
            return fail(Error::InvalidResultStride);

        const float delta_time=ReadBeFloat(info,0x10Cu);
        const float damp_div_tau=ReadBeFloat(info,0x50u);
        const float damp_div_tau_dt=RoundedMultiply(damp_div_tau,delta_time);
        const auto num_steps=std::bit_cast<std::int32_t>(
            ReadBe32(info,0x114u));
        const float step_count=static_cast<float>(
            static_cast<double>(num_steps));
        const float steps_dt=RoundedMultiply(step_count,delta_time);

        std::uint32_t schema_cursor=0;
        if(!AddAddress(schema_address,kSchemaUnitBytes,
                       kSchemaUnitBytes,schema_cursor))
            return fail(Error::AddressWrap);
        std::uint32_t temp_cursor=temp_address;
        std::vector<PendingResult> pending;
        pending.reserve(16u);
        bool terminated=false;

        for(std::size_t record=0;record<kMaxSchemaRecords;++record) {
            const auto unit=address_space_.ResolveLocked(
                schema_cursor,kSchemaUnitBytes);
            if(unit.size()!=kSchemaUnitBytes)
                return fail(Error::UnmappedSchemaStream);
            const std::span<const std::byte> schema_unit(
                unit.data(),unit.size());
            // The USA big-endian build writes the schema type into byte +3
            // of the first 32-bit lane; byte +1 is the result stride.
            const std::uint8_t type=
                std::to_integer<std::uint8_t>(schema_unit[3]);
            if(type==0u) {
                terminated=true;
                break;
            }
            if(type==1u) {
                stream.result_stride=
                    std::to_integer<std::uint8_t>(schema_unit[1]);
                stream.body_a=ReadBe16(schema_unit,4u);
                stream.body_b=ReadBe16(schema_unit,6u);
                stream.results=ReadBe32(schema_unit,8u);
                stream.constraint=ReadBe32(schema_unit,0x0Cu);
                if(stream.results && stream.result_stride<8u)
                    return fail(Error::InvalidResultStride);
                if(!AddAddress(schema_cursor,kSchemaUnitBytes,
                               kSchemaUnitBytes,schema_cursor))
                    return fail(Error::AddressWrap);
                continue;
            }
            if(type==2u) {
                const std::uint32_t offset=ReadBe32(schema_unit,4u);
                if(offset<kSchemaUnitBytes ||
                   (offset&(kSchemaUnitBytes-1u))!=0u ||
                   !AddAddress(schema_cursor,offset,kSchemaUnitBytes,
                               schema_cursor))
                    return fail(Error::InvalidSchemaJump);
                continue;
            }
            if(type==3u) {
                const std::uint8_t count=
                    std::to_integer<std::uint8_t>(schema_unit[4]);
                const std::uint64_t displacement=
                    std::uint64_t(stream.result_stride)*count;
                if(stream.results &&
                   !AddAddress(stream.results,displacement,0u,stream.results))
                    return fail(Error::AddressWrap);
                if(!AddAddress(schema_cursor,kSchemaUnitBytes,
                               kSchemaUnitBytes,schema_cursor))
                    return fail(Error::AddressWrap);
                continue;
            }
            if(type!=5u)
                return fail(Error::UnsupportedSchema);

            const auto bilateral=address_space_.ResolveLocked(
                schema_cursor,kBilateralSchemaBytes);
            if(bilateral.size()!=kBilateralSchemaBytes)
                return fail(Error::UnmappedSchemaStream);
            const std::span<const std::byte> jacobian(
                bilateral.data(),bilateral.size());

            if(stream.results) {
                std::uint32_t accumulator_a_address=0;
                std::uint32_t accumulator_b_address=0;
                if(!AddAddress(accumulator_address,
                    std::uint64_t(stream.body_a)*kAccumulatorBytes,
                    kAccumulatorBytes,accumulator_a_address) ||
                   !AddAddress(accumulator_address,
                    std::uint64_t(stream.body_b)*kAccumulatorBytes,
                    kAccumulatorBytes,accumulator_b_address))
                    return fail(Error::AddressWrap);
                const auto accumulator_a=address_space_.ResolveLocked(
                    accumulator_a_address,kAccumulatorBytes);
                const auto accumulator_b=address_space_.ResolveLocked(
                    accumulator_b_address,kAccumulatorBytes);
                if(accumulator_a.size()!=kAccumulatorBytes ||
                   accumulator_b.size()!=kAccumulatorBytes)
                    return fail(Error::UnmappedAccumulator);

                const auto temp=address_space_.ResolveLocked(temp_cursor,4u);
                if(temp.size()!=4u)return fail(Error::UnmappedSolverTemp);
                const std::span<const std::byte> temp_bytes(temp.data(),temp.size());

                std::uint32_t result_address=0;
                if(!AddAddress(stream.results,0u,8u,result_address))
                    return fail(Error::AddressWrap);
                const auto result=address_space_.ResolveLocked(result_address,8u);
                if(result.size()!=8u)return fail(Error::UnmappedResultStream);

                const std::span<const std::byte> acc_a(
                    accumulator_a.data(),accumulator_a.size());
                const std::span<const std::byte> acc_b(
                    accumulator_b.data(),accumulator_b.size());

                float velocity[3]{};
                for(std::size_t lane=0;lane<3u;++lane) {
                    const float linear_a=ReadBeFloat(acc_a,0x40u+lane*4u);
                    const float linear_b=ReadBeFloat(acc_b,0x40u+lane*4u);
                    const float angular_a=ReadBeFloat(acc_a,0x50u+lane*4u);
                    const float angular_b=ReadBeFloat(acc_b,0x50u+lane*4u);
                    const float jacobian_angular_a=
                        ReadBeFloat(jacobian,0x10u+lane*4u);
                    const float jacobian_angular_b=
                        ReadBeFloat(jacobian,0x20u+lane*4u);
                    const float row_linear=ReadBeFloat(jacobian,lane*4u);
                    const float linear_difference=RoundedSubtract(linear_a,linear_b);
                    const float angular_product_b=
                        RoundedMultiply(angular_b,jacobian_angular_b);
                    const float angular_velocity=RoundedFma(
                        angular_a,jacobian_angular_a,angular_product_b);
                    velocity[lane]=RoundedFma(
                        linear_difference,row_linear,angular_velocity);
                }

                const float impulse=ReadBeFloat(temp_bytes,0u);
                const float rhs=RoundedMultiply(
                    ReadBeFloat(jacobian,0x0Cu),damp_div_tau_dt);
                const float y_plus_x=RoundedAdd(velocity[1],velocity[0]);
                const float velocity_sum=RoundedAdd(velocity[2],y_plus_x);
                // The USA helper uses fnmsubs here: one fused
                // negative multiply-add, not a separately rounded product
                // followed by subtraction.
                const float internal=RoundedFma(-steps_dt,velocity_sum,rhs);
                pending.push_back({result_address,impulse,internal});
                if(!AddAddress(stream.results,stream.result_stride,0u,
                               stream.results))
                    return fail(Error::AddressWrap);
            }

            if(!AddAddress(temp_cursor,4u,0u,temp_cursor) ||
               !AddAddress(schema_cursor,kBilateralSchemaBytes,
                           kSchemaUnitBytes,schema_cursor))
                return fail(Error::AddressWrap);
        }
        if(!terminated)return fail(Error::UnterminatedSchemaStream);

        // All pointers, schema extents and result destinations have been
        // validated before the first write, so malformed later records cannot
        // leave a partially exported result array.
        for(const auto& write:pending) {
            const auto result=address_space_.ResolveLocked(write.address,8u);
            if(result.size()!=8u)return fail(Error::UnmappedResultStream);
            WriteBeFloat(result,0u,write.impulse);
            WriteBeFloat(result,4u,write.internal);
        }
        WriteBe32(initial_header,0u,0u);
        return Status::Processed;
    } catch(...) {
        last_error_.store(Error::UnmappedSchemaStream,
                          std::memory_order_relaxed);
        return Status::Rejected;
    }
}

} // namespace hulk::eor::havok
