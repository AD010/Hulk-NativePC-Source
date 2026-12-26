#pragma once

// Native x64 translation of the USA BUILD_ACCUMULATORS motion dispatch.
// This is a host data contract: no PPC pointers, guest structs or XDK types.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::havok::native {

struct alignas(16) Vector4 {
    std::array<float,4> lane{};
    constexpr float& operator[](std::size_t index) noexcept { return lane[index]; }
    constexpr const float& operator[](std::size_t index) const noexcept { return lane[index]; }
};
static_assert(sizeof(Vector4)==16u && alignof(Vector4)==16u);

struct alignas(16) Matrix3 {
    // Havok stores matrix columns, each as one 16-byte vector.
    std::array<Vector4,3> column{};
};
static_assert(sizeof(Matrix3)==48u && alignof(Matrix3)==16u);

// Values verified from the USA MotionType reflection table at 0x8204B818.
// MOTION_MAX_ID is a sentinel, not a valid body type.
enum class MotionType : std::uint8_t {
    Invalid=0,
    Dynamic=1,
    SphereInertia=2,
    StabilizedSphereInertia=3,
    BoxInertia=4,
    StabilizedBoxInertia=5,
    Keyframed=6,
    Fixed=7,
    ThinBoxInertia=8,
    Character=9,
    MaxId=10
};

enum class AccumulatorType : std::uint8_t {
    RigidBody=0,
    KeyframedRigidBody=1,
    NoGravityRigidBody=2
};

struct StepInfo {
    float start_time=0.0f;
    float end_time=0.0f;
    float delta_time=0.0f;
    float inverse_delta_time=0.0f;
};

// Explicit native fields required by the matched helper. This structure is
// deliberately NOT a serialized hkpMotion or a copy of the 32-bit PPC ABI.
struct MotionStateView {
    Matrix3 transform_rotation{};
    Vector4 center_of_mass0{};
    Vector4 center_of_mass1{};
    float linear_damping=0.0f;
    float angular_damping=0.0f;
    std::uint32_t deactivation_class=0u;
};

struct RigidMotion {
    MotionType type=MotionType::Invalid;
    MotionStateView state{};
    Vector4 inertia_and_mass_inverse{};
    Vector4 linear_velocity{};
    Vector4 angular_velocity{};
    float gravity_factor=1.0f;
};

// Native 0x80-byte output slot: its stride is directly observed in the USA
// job loop; the member offsets follow the pinned Havok-family accumulator
// declaration and are asserted here for the host ABI. No guest pointer is kept.
struct alignas(16) VelocityAccumulator {
    AccumulatorType type=AccumulatorType::RigidBody;
    // The USA helper writes byte +1: zero for dynamic-force accumulator
    // families, one for Fixed and Keyframed. It is not inert ABI padding.
    std::uint8_t type_auxiliary=0u;
    std::array<std::byte,2> type_padding{};
    std::uint32_t deactivation_class=0u;
    float gravity_factor=0.0f;
    std::array<std::byte,4> vector_alignment_padding{};
    Vector4 linear_velocity{};
    Vector4 angular_velocity{};
    Vector4 inverse_masses{};
    Vector4 scratch0{};
    Matrix3 scratch123{};
};
static_assert(sizeof(VelocityAccumulator)==0x80u);
static_assert(alignof(VelocityAccumulator)==16u);
static_assert(offsetof(VelocityAccumulator,type)==0x00u);
static_assert(offsetof(VelocityAccumulator,type_auxiliary)==0x01u);
static_assert(offsetof(VelocityAccumulator,type_padding)==0x02u);
static_assert(offsetof(VelocityAccumulator,deactivation_class)==0x04u);
static_assert(offsetof(VelocityAccumulator,gravity_factor)==0x08u);
static_assert(offsetof(VelocityAccumulator,linear_velocity)==0x10u);
static_assert(offsetof(VelocityAccumulator,angular_velocity)==0x20u);
static_assert(offsetof(VelocityAccumulator,inverse_masses)==0x30u);
static_assert(offsetof(VelocityAccumulator,scratch0)==0x40u);
static_assert(offsetof(VelocityAccumulator,scratch123)==0x50u);

enum class BuildAccumulatorStatus : std::uint8_t {
    Completed,
    InvalidArgument,
    UnsupportedMotionType // retained for API compatibility; USA motion values are skipped instead
};

// USA-dispatch-matched native translation of the
// hkRigidMotionUtilApplyForcesAndBuildAccumulators contract. The USA table,
// numeric motion cases, helper extent, and swept-center/angular-basis VMX
// fused-arithmetic sequences are byte-verified against the pinned mapped USA
// image (CP355). This remains a bounded helper translation, not a full
// per-instruction differential of every operation or an integrated
// hkpWorld/solver implementation.
//
// The caller passes motions already resolved by its native world/entity
// layer; the historical +0xD0 entity-to-motion adjustment and +0x80 output
// stride are consumed at the job boundary, not as guest pointer arithmetic
// in this function. Motions are processed in reverse order, as in USA PPC.
//
// USA evidence: helper 0x8252CD00, 1,108 bytes, SHA-256
// c2e3cb5c6ab5eaddb5d2b243b92d19a501e65d9c5b02713a377c07ccac0d63b9.
// USA MotionType table: 0x8204B818, 11 entries, SHA-256
// 0a5226def997625caa39ee4babf8777fb7990397ca308c3154b11066a0035a82.
[[nodiscard]] BuildAccumulatorStatus BuildAccumulators(
    std::span<RigidMotion* const> motions,
    std::span<VelocityAccumulator> output,
    const StepInfo& step) noexcept;

// Native executor for the USA BUILD_ACCUMULATORS job payload. The PPC caller
// passes entityMotions + firstEntityIndex*4 and output +
// (firstEntityIndex+1)*0x80, then supplies a 16-bit entity count. This API
// represents those ranges as Win64 spans and never interprets guest pointers.
[[nodiscard]] BuildAccumulatorStatus ExecuteBuildAccumulatorJob(
    std::span<RigidMotion* const> entity_motions,
    std::uint16_t first_entity_index,
    std::uint16_t entity_count,
    std::span<VelocityAccumulator> accumulator_slots,
    const StepInfo& step) noexcept;

} // namespace hulk::eor::havok::native
