#include "../native_port/src/eor_havok_native_job_pop_dispatch.h"

#include <array>
#include <cassert>
#include <bit>
#include <cfenv>
#include <cstddef>
#include <cstdint>
#include <span>

using namespace hulk::eor::havok;

namespace {
constexpr std::uint32_t G=0x20000000u;
constexpr std::uint32_t D=G+0x1000u;
constexpr std::uint32_t W=G+0x3000u;
constexpr std::uint32_t P=G+0x5000u;
constexpr std::uint32_t S=G+0x8000u;
constexpr std::uint32_t TASK=G+0xA000u;
constexpr std::uint32_t ACC=G+0xB000u;
constexpr std::uint32_t SCHEMAS=G+0xC000u;
constexpr std::uint32_t TEMP=G+0xD000u;
constexpr std::uint32_t RESULTS=G+0xE000u;
constexpr std::uint32_t CONSTRAINT=G+0xF000u;

void Put16(std::span<std::byte> bytes,std::size_t offset,std::uint16_t value) {
    bytes[offset]=std::byte((value>>8u)&0xFFu);
    bytes[offset+1u]=std::byte(value&0xFFu);
}
void Put32(std::span<std::byte> bytes,std::size_t offset,std::uint32_t value) {
    bytes[offset]=std::byte((value>>24u)&0xFFu);
    bytes[offset+1u]=std::byte((value>>16u)&0xFFu);
    bytes[offset+2u]=std::byte((value>>8u)&0xFFu);
    bytes[offset+3u]=std::byte(value&0xFFu);
}
void PutFloat(std::span<std::byte> bytes,std::size_t offset,float value) {
    Put32(bytes,offset,std::bit_cast<std::uint32_t>(value));
}
std::uint32_t Get32(std::span<const std::byte> bytes,std::size_t offset) {
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset]))<<24u)|
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u]))<<16u)|
        (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u]))<<8u)|
        std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}

struct Fixture {
    alignas(16) std::array<std::byte,0xC8> destination{};
    alignas(16) std::array<std::byte,0x2C4> worker{};
    alignas(16) std::array<std::byte,0x70> source{};
    std::array<std::byte,0x14> task{};
    std::array<std::byte,0x100> accumulators{};
    std::array<std::byte,0x50> schemas{};
    std::array<std::byte,4> solver_temp{};
    std::array<std::byte,8> results{};
    std::array<std::byte,0x80> job{};
    NativeHavokCompletionAddressSpace address_space;

    Fixture() {
        destination.fill(std::byte{0xA5});
        worker.fill(std::byte{0x35});
        results.fill(std::byte{0xCD});

        // In the recovered worker ABI, prepared_context[0] is the worker
        // context and the solver-info block begins at worker+0x1A0.
        Put32(worker,0x6Cu,S);
        PutFloat(worker,0x1F0u,0.5f);   // solverInfo +0x50, dampDivTau
        PutFloat(worker,0x1F8u,0.25f);  // solverInfo +0x58, dampDivFrictionTau
        PutFloat(worker,0x2ACu,0.1f);   // solverInfo +0x10C, deltaTime
        Put32(worker,0x2B4u,2u);        // solverInfo +0x114, numSteps

        Put32(task,0x08u,ACC);
        Put32(task,0x0Cu,SCHEMAS);
        Put32(task,0x10u,TEMP);

        // The schema stream begins with a 16-byte header. The PPC helper
        // reads the one-byte stride at +1, BE body indices at +4/+6,
        // and the result pointer at +8. Type bytes are in the low byte
        // of each BE first word (+3).
        schemas[1]=std::byte{8};
        schemas[3]=std::byte{1};
        Put16(schemas,4u,0u);
        Put16(schemas,6u,1u);
        Put32(schemas,8u,RESULTS);
        Put32(schemas,0x0Cu,CONSTRAINT);

        // One 1D bilateral row: linear0.w = 2.0, zero angular/linear xyz.
        schemas[0x13u]=std::byte{5};
        PutFloat(schemas,0x1Cu,2.0f);
        // The END schema at +0x40 is zero-initialized.

        PutFloat(solver_temp,0u,1.25f);
        Put16(job,0u,10u);              // USA worker switch selector 10.
        Put32(job,0x10u,TASK);          // hkpSolveConstraintBatchTask*.

        address_space.Register(D,destination);
        address_space.Register(W,worker);
        address_space.Register(S,source);
        address_space.Register(TASK,task);
        address_space.Register(ACC,accumulators);
        address_space.Register(SCHEMAS,schemas);
        address_space.Register(TEMP,solver_temp);
        address_space.Register(RESULTS,results);
    }
};

void TestPpcSolverExportFixture() {
    Fixture fixture;
    NativeHavokCpuTaskDispatcher dispatcher(fixture.address_space);
    const int old_rounding=std::fegetround();
    assert(old_rounding!=-1);
    assert(std::fesetround(FE_UPWARD)==0);

    const auto status=dispatcher.PrepareAndProcess(
        D,W,P,1u,std::span<const std::byte>(fixture.job));
    assert(status==NativeHavokCpuTaskDispatchStatus::Processed);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::None);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==10u);
    assert(dispatcher.LastSolverExportError()==NativeHavokSolverExportError::None);
    assert(std::fegetround()==FE_UPWARD);

    // Captured from the original USA PPC helper 0x8292E0C0 using the
    // same schema, solver info, accumulator and temp bytes.
    assert(Get32(fixture.results,0u)==0x3FA00000u);
    assert(Get32(fixture.results,4u)==0x3DCCCCCDu);
    assert(Get32(fixture.schemas,0u)==0u);

    assert(std::fesetround(old_rounding)==0);
}

void TestUnsupportedSchemaFailsBeforeWrites() {
    Fixture fixture;
    NativeHavokCpuTaskDispatcher dispatcher(fixture.address_space);
    assert(dispatcher.PrepareAndProcess(D,W,P,J,fixture.job)==
           NativeHavokCpuTaskDispatchStatus::Processed);

    fixture.results.fill(std::byte{0xCD});
    // The completed export writes numBreached over the first four header
    // bytes, including the result stride. Restore the complete header.
    fixture.schemas[0]=std::byte{0};
    fixture.schemas[1]=std::byte{8};
    fixture.schemas[2]=std::byte{0};
    fixture.schemas[3]=std::byte{1};
    // Keep the first valid bilateral row, then place an unsupported row
    // after it. The exporter must validate the complete schema stream before
    // committing the first row's otherwise-valid result bytes.
    fixture.schemas[0x43u]=std::byte{9}; // Late 1D friction schema is unsupported.
    const auto before_results=fixture.results;
    const auto before_header=std::array<std::byte,4>{
        fixture.schemas[0],fixture.schemas[1],
        fixture.schemas[2],fixture.schemas[3]};

    const auto status=dispatcher.Process(D,fixture.job);
    assert(status==NativeHavokCpuTaskDispatchStatus::Rejected);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::SolverExportRejected);
    assert(dispatcher.LastTaskSubtype()==10u);
    assert(dispatcher.LastSolverExportError()==
           NativeHavokSolverExportError::UnsupportedSchema);
    assert(fixture.results==before_results);
    assert(fixture.schemas[0]==before_header[0]);
    assert(fixture.schemas[1]==before_header[1]);
    assert(fixture.schemas[2]==before_header[2]);
    assert(fixture.schemas[3]==before_header[3]);
}
} // namespace

int main() {
    TestPpcSolverExportFixture();
    TestUnsupportedSchemaFailsBeforeWrites();
    return 0;
}
