#include "eor_havok_motion_accumulator.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <bit>
#include <iostream>

using namespace hulk::eor::havok::native;

namespace {
void Check(bool condition,const char* message) {
    if(!condition) {
        std::cerr<<"Native Havok accumulator regression failed: "<<message<<'\n';
        std::exit(1);
    }
}
bool Near(float actual,float expected,float epsilon=1.0e-6f) {
    return std::fabs(actual-expected)<=epsilon;
}
Vector4 V(float x,float y,float z,float w=0.0f) {
    return Vector4{{x,y,z,w}};
}
Matrix3 Identity() {
    return Matrix3{{
        V(1,0,0),V(0,1,0),V(0,0,1)
    }};
}
RigidMotion MakeMotion(MotionType type) {
    RigidMotion m{};
    m.type=type;
    m.state.transform_rotation=Identity();
    m.state.center_of_mass0=V(0,2,4,10);
    m.state.center_of_mass1=V(10,12,14,0.5f);
    m.state.linear_damping=0.5f;
    m.state.angular_damping=0.25f;
    m.state.deactivation_class=7u;
    m.inertia_and_mass_inverse=V(1,2,3,4);
    m.linear_velocity=V(4,8,12,16);
    m.angular_velocity=V(2,4,6,8);
    m.gravity_factor=0.75f;
    return m;
}
bool SameVector(const Vector4& a,const Vector4& b) {
    for(std::size_t i=0;i<4u;++i)if(a[i]!=b[i])return false;
    return true;
}
bool SameMatrix(const Matrix3& a,const Matrix3& b) {
    for(std::size_t c=0;c<3u;++c)
        if(!SameVector(a.column[c],b.column[c]))return false;
    return true;
}
bool SameAccumulator(const VelocityAccumulator& a,const VelocityAccumulator& b) {
    return a.type==b.type &&
        a.type_auxiliary==b.type_auxiliary &&
        a.type_padding==b.type_padding &&
        a.deactivation_class==b.deactivation_class &&
        a.gravity_factor==b.gravity_factor &&
        a.vector_alignment_padding==b.vector_alignment_padding &&
        SameVector(a.linear_velocity,b.linear_velocity) &&
        SameVector(a.angular_velocity,b.angular_velocity) &&
        SameVector(a.inverse_masses,b.inverse_masses) &&
        SameVector(a.scratch0,b.scratch0) &&
        SameMatrix(a.scratch123,b.scratch123);
}
VelocityAccumulator SentinelAccumulator() {
    VelocityAccumulator a{};
    a.type=AccumulatorType::NoGravityRigidBody;
    a.type_auxiliary=0xA5u;
    a.type_padding={std::byte{2},std::byte{3}};
    a.deactivation_class=0x12345678u;
    a.gravity_factor=9.25f;
    a.vector_alignment_padding={std::byte{4},std::byte{5},std::byte{6},std::byte{7}};
    a.linear_velocity=V(11,12,13,14);
    a.angular_velocity=V(21,22,23,24);
    a.inverse_masses=V(31,32,33,34);
    a.scratch0=V(41,42,43,44);
    a.scratch123=Matrix3{{V(51,52,53,54),V(61,62,63,64),V(71,72,73,74)}};
    return a;
}

void TestBoxFamily() {
    for(const auto type:{MotionType::Invalid,MotionType::BoxInertia,
                         MotionType::StabilizedBoxInertia,MotionType::ThinBoxInertia}) {
        auto motion=MakeMotion(type);
        // Non-identity orthonormal rotation about +Z.
        motion.state.transform_rotation=Matrix3{{
            V(0,1,0),V(-1,0,0),V(0,0,1)
        }};
        std::array<RigidMotion*,1> motions{&motion};
        std::array<VelocityAccumulator,1> output{SentinelAccumulator()};
        const StepInfo step{11.0f,11.5f,0.5f,2.0f};
        Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
              "box-family status");
        const auto& a=output[0];
        Check(a.type==AccumulatorType::RigidBody,"box-family accumulator type");
        Check(a.type_auxiliary==0u,"box-family auxiliary byte is cleared");
        Check(a.deactivation_class==7u,"box-family deactivation class");
        Check(a.gravity_factor==SentinelAccumulator().gravity_factor,"box-family preserves caller-owned slot +0x08");
        Check(SameVector(motion.linear_velocity,V(3,6,9,12)),"linear damping");
        Check(SameVector(motion.angular_velocity,V(1.75f,3.5f,5.25f,7.0f)),"angular damping");
        Check(SameVector(a.inverse_masses,motion.inertia_and_mass_inverse),"box-family inverse masses");
        Check(SameVector(a.linear_velocity,motion.linear_velocity),"box-family linear velocity output");
        Check(SameVector(a.scratch0,V(5.0f,7.0f,9.0f,5.25f)),"4-lane swept COM interpolation");
        Check(SameVector(a.scratch123.column[0],V(0,-1,0,1)),"USA transposed matrix column 0 and homogeneous lane");
        Check(SameVector(a.scratch123.column[1],V(1,0,0,1)),"USA transposed matrix column 1 and homogeneous lane");
        Check(SameVector(a.scratch123.column[2],V(0,0,1,1)),"USA transposed matrix column 2 and homogeneous lane");
        Check(SameVector(a.angular_velocity,V(3.5f,-1.75f,5.25f,10.5f)),
              "angular velocity transformed to inertia frame");
    }
}
void TestSphereAndCharacter() {
    for(const auto type:{MotionType::SphereInertia,MotionType::StabilizedSphereInertia,
                         MotionType::Character}) {
        auto motion=MakeMotion(type);
        motion.state.transform_rotation=Matrix3{{
            V(0,1,0),V(-1,0,0),V(0,0,1)
        }};
        std::array<RigidMotion*,1> motions{&motion};
        std::array<VelocityAccumulator,1> output{SentinelAccumulator()};
        const StepInfo step{11.0f,11.5f,0.5f,2.0f};
        Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
              "sphere family status");
        const auto& a=output[0];
        Check(a.type==(type==MotionType::Character
              ?AccumulatorType::NoGravityRigidBody:AccumulatorType::RigidBody),
              "sphere/character accumulator type");
        Check(a.type_auxiliary==1u,"sphere/character auxiliary byte is set");
        Check(a.deactivation_class==7u,"sphere deactivation class");
        Check(a.gravity_factor==SentinelAccumulator().gravity_factor,"sphere family preserves caller-owned slot +0x08");
        Check(SameVector(a.angular_velocity,motion.angular_velocity),
              "sphere angular velocity is not rotated");
        Check(SameVector(a.linear_velocity,motion.linear_velocity),
              "sphere linear velocity output");
        Check(SameMatrix(a.scratch123,Identity()),"sphere inertia frame is identity");
        Check(SameVector(a.scratch0,V(5.0f,7.0f,9.0f,5.25f)),
              "sphere swept COM interpolation");
    }
}

void TestKeyframedAndFixed() {
    {
        auto motion=MakeMotion(MotionType::Keyframed);
        const auto linear_before=motion.linear_velocity;
        const auto angular_before=motion.angular_velocity;
        std::array<RigidMotion*,1> motions{&motion};
        auto sentinel=SentinelAccumulator();
        std::array<VelocityAccumulator,1> output{sentinel};
        const StepInfo step{11.0f,11.5f,0.5f,2.0f};
        Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
              "keyframed status");
        const auto& a=output[0];
        Check(a.type==AccumulatorType::KeyframedRigidBody,"keyframed type");
        Check(a.type_auxiliary==1u,"keyframed auxiliary byte is set");
        Check(SameVector(a.inverse_masses,V(0,0,0,0)),"keyframed inverse masses zero");
        Check(SameVector(a.scratch0,motion.state.center_of_mass1),"keyframed end COM");
        Check(SameVector(a.linear_velocity,linear_before),"keyframed linear velocity");
        Check(SameVector(a.angular_velocity,angular_before),"keyframed angular velocity");
        Check(SameMatrix(a.scratch123,Identity()),"keyframed identity frame");
        Check(a.deactivation_class==sentinel.deactivation_class,
              "keyframed deactivation class untouched");
        Check(a.gravity_factor==SentinelAccumulator().gravity_factor,"keyframed preserves caller-owned slot +0x08");
        Check(SameVector(motion.linear_velocity,linear_before)&&
              SameVector(motion.angular_velocity,angular_before),
              "keyframed motion is not damped");
    }
    {
        auto motion=MakeMotion(MotionType::Fixed);
        std::array<RigidMotion*,1> motions{&motion};
        auto sentinel=SentinelAccumulator();
        std::array<VelocityAccumulator,1> output{sentinel};
        const StepInfo step{11.0f,11.5f,0.5f,2.0f};
        Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
              "fixed status");
        const auto& a=output[0];
        Check(a.type==AccumulatorType::KeyframedRigidBody,"fixed type");
        Check(a.type_auxiliary==1u,"fixed auxiliary byte is set");
        Check(a.gravity_factor==SentinelAccumulator().gravity_factor,"fixed preserves caller-owned slot +0x08");
        Check(a.deactivation_class==sentinel.deactivation_class,
              "fixed deactivation class untouched");
        Check(SameVector(a.inverse_masses,V(0,0,0,0)),"fixed inverse masses zero");
        Check(SameVector(a.linear_velocity,V(0,0,0,0)),"fixed linear velocity zero");
        Check(SameVector(a.angular_velocity,V(0,0,0,0)),"fixed angular velocity zero");
        Check(SameVector(a.scratch0,V(0,0,0,0)),"fixed scratch0 zero");
        Check(SameMatrix(a.scratch123,Matrix3{}),"fixed matrix zero");
    }
}


void TestCenterInterpolationUsesVmxFusedMultiplyAdd() {
    auto motion=MakeMotion(MotionType::BoxInertia);
    constexpr float epsilon=0x1p-23f;
    motion.state.center_of_mass0=V(0x1p23f,0.0f,0.0f,0.0f);
    motion.state.center_of_mass1=V(1.0f-epsilon,0.0f,0.0f,1.0f);
    std::array<RigidMotion*,1> motions{&motion};
    std::array<VelocityAccumulator,1> output{SentinelAccumulator()};
    const float amount=1.0f+epsilon;
    const StepInfo step{amount,amount,0.0f,0.0f};
    Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
          "VMX swept-center interpolation status");
    constexpr float expected=-0x1p-46f;
    Check(std::bit_cast<std::uint32_t>(output[0].scratch0[0])==
          std::bit_cast<std::uint32_t>(expected),
          "swept-center VMADD retains the fused cancellation residual");
}

void TestRotationUsesVmxFusedMultiplyAdd() {
    auto motion=MakeMotion(MotionType::BoxInertia);
    constexpr float epsilon=0x1p-23f;
    const float above_one=1.0f+epsilon;
    const float below_one=1.0f-epsilon;

    // Build the post-transpose inertia frame so lane 0 detects the first
    // VMADD (CF28), while lane 1 detects the second VMADD (CF2C).
    motion.state.transform_rotation=Matrix3{{
        V(-1.0f,below_one,0.0f,0.0f),
        V(-1.0f,0.0f,below_one,0.0f),
        V(0.0f,0.0f,0.0f,0.0f)
    }};
    // The transpose produces:
    // lane 0: col0=-1, col1=below_one, col2=0;
    // lane 1: col0=-1, col1=0, col2=below_one.
    motion.angular_velocity=V(1.0f,above_one,above_one,0.0f);
    std::array<RigidMotion*,1> motions{&motion};
    std::array<VelocityAccumulator,1> output{SentinelAccumulator()};
    const StepInfo step{0.0f,0.0f,0.0f,0.0f};
    Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
          "VMX rotation FMA status");
    constexpr float expected=-0x1p-46f;
    const auto expected_bits=std::bit_cast<std::uint32_t>(expected);
    Check(std::bit_cast<std::uint32_t>(output[0].angular_velocity[0])==expected_bits,
          "first VMADD retains the fused cancellation residual");
    Check(std::bit_cast<std::uint32_t>(output[0].angular_velocity[1])==expected_bits,
          "second VMADD retains the fused cancellation residual");
}

void TestFusedPpcDampingRounding() {
    auto motion=MakeMotion(MotionType::BoxInertia);
    motion.state.linear_damping=0x1.7cc94p-1f;
    motion.state.angular_damping=0x1.7cc94p-1f;
    motion.linear_velocity=V(1.0f,1.0f,1.0f,1.0f);
    motion.angular_velocity=V(1.0f,1.0f,1.0f,1.0f);
    std::array<RigidMotion*,1> motions{&motion};
    std::array<VelocityAccumulator,1> output{SentinelAccumulator()};
    const StepInfo step{0.0f,0x1.cbd42ap-1f,0x1.cbd42ap-1f,0.0f};
    Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
          "fused damping status");
    constexpr std::uint32_t expected=0x3eaa03cbu;
    Check(std::bit_cast<std::uint32_t>(motion.linear_velocity[0])==expected,
          "linear damping uses one fnmsubs rounding");
    Check(std::bit_cast<std::uint32_t>(motion.angular_velocity[0])==expected,
          "angular damping uses one fnmsubs rounding");
    Check(std::bit_cast<std::uint32_t>(output[0].linear_velocity[0])==expected,
          "accumulator receives the fused linear result");
}

void TestDynamicAndUnknownMotionTypes() {
    auto dynamic=MakeMotion(MotionType::Dynamic);
    auto accumulator=SentinelAccumulator();
    const auto before=accumulator;
    const auto linear=dynamic.linear_velocity;
    const auto angular=dynamic.angular_velocity;
    std::array<RigidMotion*,1> motions{&dynamic};
    std::array<VelocityAccumulator,1> output{accumulator};
    const StepInfo step{11.0f,11.5f,0.5f,2.0f};
    Check(BuildAccumulators(motions,output,step)==BuildAccumulatorStatus::Completed,
          "dynamic status");
    Check(SameAccumulator(output[0],before),"dynamic output untouched");
    Check(SameVector(dynamic.linear_velocity,linear)&&
          SameVector(dynamic.angular_velocity,angular),"dynamic motion untouched");

    // In the USA body, cmplwi type,9 followed by bgt to 0x8252D108
    // skips unsupported values instead of failing the whole batch.
    auto valid=MakeMotion(MotionType::BoxInertia);
    auto unknown=MakeMotion(MotionType::MaxId);
    std::array<RigidMotion*,2> mixed{&valid,&unknown};
    auto sentinel0=SentinelAccumulator();
    auto sentinel1=SentinelAccumulator();
    std::array<VelocityAccumulator,2> mixed_output{sentinel0,sentinel1};
    Check(BuildAccumulators(mixed,mixed_output,step)==BuildAccumulatorStatus::Completed,
          "unknown motion type is skipped");
    Check(SameAccumulator(mixed_output[1],sentinel1),
          "unknown motion output slot remains untouched");
    Check(mixed_output[0].type==AccumulatorType::RigidBody &&
          mixed_output[0].type_auxiliary==0u,
          "valid motion in same batch is still processed");

    auto out_of_range=MakeMotion(static_cast<MotionType>(255u));
    std::array<RigidMotion*,1> unknown_only{&out_of_range};
    std::array<VelocityAccumulator,1> unknown_output{SentinelAccumulator()};
    const auto unknown_before=unknown_output[0];
    Check(BuildAccumulators(unknown_only,unknown_output,step)==
          BuildAccumulatorStatus::Completed,"out-of-range type skips cleanly");
    Check(SameAccumulator(unknown_output[0],unknown_before),
          "out-of-range type output untouched");

    std::array<RigidMotion*,1> one{&valid};
    Check(BuildAccumulators(one,std::span<VelocityAccumulator>{},step)==
          BuildAccumulatorStatus::InvalidArgument,"short output rejected");
    std::array<RigidMotion*,1> null_motion{nullptr};
    Check(BuildAccumulators(null_motion,mixed_output,step)==
          BuildAccumulatorStatus::InvalidArgument,"null host motion rejected");
}

void TestBuildAccumulatorJobWindow() {
    auto before0=MakeMotion(MotionType::Dynamic);
    auto before1=MakeMotion(MotionType::Dynamic);
    auto box=MakeMotion(MotionType::BoxInertia);
    auto sphere=MakeMotion(MotionType::SphereInertia);
    auto after=MakeMotion(MotionType::Dynamic);
    std::array<RigidMotion*,5> entities{
        &before0,&before1,&box,&sphere,&after
    };
    std::array<VelocityAccumulator,6> output{};
    for(auto& slot:output)slot=SentinelAccumulator();
    const auto original=output;
    const StepInfo step{11.0f,11.5f,0.5f,2.0f};

    Check(ExecuteBuildAccumulatorJob(entities,2u,2u,output,step)==
          BuildAccumulatorStatus::Completed,
          "job executor accepts valid USA entity window");

    // The USA body advances the entity-pointer list by firstIndex*4 and
    // advances the accumulator destination by (firstIndex+1)*0x80.
    Check(SameAccumulator(output[0],original[0]) &&
          SameAccumulator(output[1],original[1]) &&
          SameAccumulator(output[2],original[2]),
          "job leaves accumulator prefix including reserved slot zero untouched");
    Check(output[3].type==AccumulatorType::RigidBody &&
          output[3].type_auxiliary==0u,
          "job writes first selected motion at output firstIndex+1");
    Check(output[4].type==AccumulatorType::RigidBody &&
          output[4].type_auxiliary==1u,
          "job writes second selected motion at next 0x80-byte slot");
    Check(SameAccumulator(output[5],original[5]),
          "job leaves accumulator suffix untouched");
    Check(SameVector(before0.linear_velocity,V(4,8,12,16)) &&
          SameVector(before1.linear_velocity,V(4,8,12,16)) &&
          SameVector(after.linear_velocity,V(4,8,12,16)),
          "job does not process motions outside selected entity window");

    auto invalid_output=original;
    Check(ExecuteBuildAccumulatorJob(entities,5u,1u,invalid_output,step)==
          BuildAccumulatorStatus::InvalidArgument,
          "job rejects entity window beyond motion span");
    Check(SameAccumulator(invalid_output[3],original[3]),
          "invalid motion window does not partially write output");

    std::span<VelocityAccumulator> short_output{invalid_output.data(),4u};
    Check(ExecuteBuildAccumulatorJob(entities,2u,2u,short_output,step)==
          BuildAccumulatorStatus::InvalidArgument,
          "job rejects output window too short for firstIndex+1 offset");
    Check(SameAccumulator(invalid_output[3],original[3]),
          "invalid output window does not mutate motion/output");
}

} // namespace

int main() {
    TestBoxFamily();
    TestSphereAndCharacter();
    TestKeyframedAndFixed();
    TestFusedPpcDampingRounding();
    TestRotationUsesVmxFusedMultiplyAdd();
    TestCenterInterpolationUsesVmxFusedMultiplyAdd();
    TestDynamicAndUnknownMotionTypes();
    TestBuildAccumulatorJobWindow();
    std::cout<<"Native USA Havok motion accumulator PASS\n";
    return 0;
}
