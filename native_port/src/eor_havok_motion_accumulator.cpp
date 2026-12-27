#include "eor_havok_motion_accumulator.h"

#include <algorithm>
#include <cmath>

namespace hulk::eor::havok::native {
namespace {

constexpr Vector4 ZeroVector() noexcept {
    return Vector4{{0.0f,0.0f,0.0f,0.0f}};
}

constexpr Matrix3 ZeroMatrix() noexcept {
    return Matrix3{{ZeroVector(),ZeroVector(),ZeroVector()}};
}

constexpr Matrix3 IdentityMatrix() noexcept {
    return Matrix3{{
        Vector4{{1.0f,0.0f,0.0f,0.0f}},
        Vector4{{0.0f,1.0f,0.0f,0.0f}},
        Vector4{{0.0f,0.0f,1.0f,0.0f}}
    }};
}

// Byte-matched to USA helper 0x824CE160 (92 bytes,
// SHA-256 3267a1a36ee6775f6103088f736367c342accbf42433fc1b10f391b305958465):
// transpose the nine xyz matrix terms, then write the title's 1.0 constant
// into lane w at destination +0x0C/+0x1C/+0x2C. This is intentionally
// different from the zero-w identity path used by sphere/keyframed motions.
constexpr Matrix3 Transpose(const Matrix3& source) noexcept {
    Matrix3 result{};
    for(std::size_t column=0;column<3u;++column) {
        for(std::size_t row=0;row<3u;++row)
            result.column[column][row]=source.column[row][column];
        result.column[column][3]=1.0f;
    }
    return result;
}

// CP355 verifies the exact USA VMX sequence at 0x8252CF24..0x8252CF30:
// VMULFP128 column0*X rounds the first product; VMADDFP at CF28 and CF2C
// each performs a fused multiply-add. Preserve that exact operation order;
// replacing either std::fma with a multiply followed by an add changes bits.
constexpr Vector4 Rotate(const Matrix3& matrix,const Vector4& value) noexcept {
    Vector4 result{};
    for(std::size_t lane=0;lane<4u;++lane) {
        // USA 0x8252CF24 performs vmulfp128 (column 0 * angular X),
        // then 0x8252CF28 and 0x8252CF2C perform two vmaddfp operations:
        // column 1 * Y + partial, followed by column 2 * Z + partial.
        // VMADD is fused; replacing these with separate multiply/add pairs
        // changes the single-precision result for cancellation-sensitive data.
        const float first=value[0]*matrix.column[0][lane];
        const float second=std::fma(value[1],matrix.column[1][lane],first);
        result[lane]=std::fma(value[2],matrix.column[2][lane],second);
    }
    return result;
}

constexpr Vector4 Interpolate4(
    const Vector4& start,const Vector4& end,float amount) noexcept {
    Vector4 result{};
    const float inverse=1.0f-amount;
    for(std::size_t lane=0;lane<4u;++lane) {
        // USA 0x8252CEFC is vmulfp128: (1-t) * swept-start.
        // USA 0x8252CF00 is vmaddfp: t * swept-end + partial.
        // Keep that exact rounding boundary; a second standalone multiply
        // followed by an add is not bit-equivalent to the original VMX path.
        const float partial=inverse*start[lane];
        result[lane]=std::fma(amount,end[lane],partial);
    }
    return result;
}

constexpr float DampingFactor(float damping,float delta_time) noexcept {
    // The USA PPC uses fnmsubs here: one fused round of 1 - damping*dt.
    float factor=std::fma(-damping,delta_time,1.0f);
    // This comparison intentionally leaves NaN unchanged, matching the
    // source branch (NaN < 0 is false); std::max would change that behavior.
    if(factor<0.0f)factor=0.0f;
    return factor;
}

void ApplyDamping(RigidMotion& motion,const StepInfo& step) noexcept {
    const float linear=DampingFactor(motion.state.linear_damping,step.delta_time);
    const float angular=DampingFactor(step.delta_time,motion.state.angular_damping);
    for(std::size_t lane=0;lane<4u;++lane) {
        motion.linear_velocity[lane]*=linear;
        motion.angular_velocity[lane]*=angular;
    }
}

Vector4 InterpolatedCenter(const RigidMotion& motion,const StepInfo& step) noexcept {
    const auto& start=motion.state.center_of_mass0;
    const auto& end=motion.state.center_of_mass1;
    const float amount=(step.start_time-start[3])*end[3];
    return Interpolate4(start,end,amount);
}

} // namespace

BuildAccumulatorStatus BuildAccumulators(
    std::span<RigidMotion* const> motions,
    std::span<VelocityAccumulator> output,
    const StepInfo& step) noexcept {
    if(output.size()<motions.size())return BuildAccumulatorStatus::InvalidArgument;

    // Null host pointers and short output spans are rejected by this Win64
    // API before mutation. The title itself does not reject unknown motion
    // values: its unsigned <=9 branch skips that motion and advances the loop.
    for(RigidMotion* motion:motions)
        if(!motion)return BuildAccumulatorStatus::InvalidArgument;

    // The USA helper 0x8252CD00 writes the accumulator type/auxiliary bytes,
    // deactivation class and vector/matrix fields, but no store targets the
    // slot word at +0x08 for any of its ten motion branches. That word is
    // caller-owned/preinitialized state; do not synthesize it from the
    // source motion's gravity factor or clear it for Fixed motions.
    for(std::size_t index=motions.size();index>0u;--index) {
        RigidMotion& motion=*motions[index-1u];
        VelocityAccumulator& accumulator=output[index-1u];

        switch(motion.type) {
        case MotionType::Dynamic:
            // Confirmed USA branch target 0x8252D108: advance the reverse
            // loop without writing this accumulator or damping the motion.
            break;

        case MotionType::Invalid:
        case MotionType::BoxInertia:
        case MotionType::StabilizedBoxInertia:
        case MotionType::ThinBoxInertia: {
            ApplyDamping(motion,step);
            accumulator.type=AccumulatorType::RigidBody;
            accumulator.type_auxiliary=0u;
            accumulator.inverse_masses=motion.inertia_and_mass_inverse;
            accumulator.linear_velocity=motion.linear_velocity;
            accumulator.scratch0=InterpolatedCenter(motion,step);
            const Matrix3 inertia_frame=Transpose(motion.state.transform_rotation);
            accumulator.scratch123=inertia_frame;
            accumulator.angular_velocity=Rotate(inertia_frame,motion.angular_velocity);
            accumulator.deactivation_class=motion.state.deactivation_class;
            break;
        }

        case MotionType::SphereInertia:
        case MotionType::StabilizedSphereInertia:
        case MotionType::Character:
            ApplyDamping(motion,step);
            accumulator.type=motion.type==MotionType::Character
                ? AccumulatorType::NoGravityRigidBody
                : AccumulatorType::RigidBody;
            // USA sphere block 0x8252CF54 sets byte +1 at 0x8252D03C.
            // Character joins this same block after writing type byte 2.
            accumulator.type_auxiliary=1u;
            accumulator.inverse_masses=motion.inertia_and_mass_inverse;
            accumulator.scratch0=InterpolatedCenter(motion,step);
            accumulator.angular_velocity=motion.angular_velocity;
            accumulator.linear_velocity=motion.linear_velocity;
            accumulator.scratch123=IdentityMatrix();
            accumulator.deactivation_class=motion.state.deactivation_class;
            accumulator.gravity_factor=motion.gravity_factor;
            break;

        case MotionType::Keyframed:
            // Keyframed motion is not damped. Its inverse masses are zero,
            // and its centre is the swept-transform end point.
            accumulator.type=AccumulatorType::KeyframedRigidBody;
            accumulator.type_auxiliary=1u;
            accumulator.inverse_masses=ZeroVector();
            accumulator.scratch0=motion.state.center_of_mass1;
            accumulator.angular_velocity=motion.angular_velocity;
            accumulator.linear_velocity=motion.linear_velocity;
            accumulator.scratch123=IdentityMatrix();
            accumulator.gravity_factor=motion.gravity_factor;
            // The USA body leaves deactivation_class untouched here.
            break;

        case MotionType::Fixed:
            accumulator.type=AccumulatorType::KeyframedRigidBody;
            accumulator.type_auxiliary=1u;
            accumulator.inverse_masses=ZeroVector();
            accumulator.linear_velocity=ZeroVector();
            accumulator.angular_velocity=ZeroVector();
            accumulator.scratch0=ZeroVector();
            accumulator.scratch123=ZeroMatrix();
            // The USA body leaves deactivation_class untouched here.
            break;

        case MotionType::MaxId:
        default:
            // USA cmplwi r11,9 / bgt 0x8252D108. Unknown values skip this
            // slot and continue the reverse loop without touching output.
            break;
        }
    }
    return BuildAccumulatorStatus::Completed;
}


BuildAccumulatorStatus ExecuteBuildAccumulatorJob(
    std::span<RigidMotion* const> entity_motions,
    std::uint16_t first_entity_index,
    std::uint16_t entity_count,
    std::span<VelocityAccumulator> accumulator_slots,
    const StepInfo& step) noexcept {
    const std::size_t motion_first=first_entity_index;
    const std::size_t output_first=motion_first+1u;
    const std::size_t count=entity_count;

    // Match the USA job caller's independently based spans. Validate both
    // ranges before touching any motion or accumulator; avoid unsigned
    // subtraction until each starting offset is known to be in range.
    if(motion_first>entity_motions.size() ||
       count>entity_motions.size()-motion_first ||
       output_first>accumulator_slots.size() ||
       count>accumulator_slots.size()-output_first)
        return BuildAccumulatorStatus::InvalidArgument;

    return BuildAccumulators(
        entity_motions.subspan(motion_first,count),
        accumulator_slots.subspan(output_first,count),
        step);
}

} // namespace hulk::eor::havok::native
