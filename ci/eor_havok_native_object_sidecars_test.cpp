#include "../native_port/src/eor_havok_native_object_sidecars.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <type_traits>

using namespace hulk::eor::havok;

namespace {
void PutBe32(std::span<std::byte> bytes,std::size_t offset,std::uint32_t value) {
    assert(offset<=bytes.size()&&bytes.size()-offset>=4u);
    bytes[offset]=std::byte((value>>24u)&0xffu);
    bytes[offset+1u]=std::byte((value>>16u)&0xffu);
    bytes[offset+2u]=std::byte((value>>8u)&0xffu);
    bytes[offset+3u]=std::byte(value&0xffu);
}
template<class Fn> void ThrowsInvalid(Fn&& fn) {
    bool thrown=false;
    try { fn(); } catch(const std::invalid_argument&) { thrown=true; }
    assert(thrown);
}
void RigidBodyMotionSidecarIsAnExactExtentPlan() {
    static_assert(std::is_trivially_copyable_v<HkpRigidBodySidecarPlan>);
    std::array<std::byte,0x200> bytes{};
    // These resemble guest vtable/motion-object addresses; neither is copied.
    PutBe32(bytes,0u,0x8204B3A8u);
    PutBe32(bytes,0xD0u,0x8204AFDCu);
    bytes[0xD8u]=std::byte{7};
    const auto plan=BuildHkpRigidBodySidecarPlan(
        {1u,0x100u},"hkpRigidBody",0x3224DE76u,0x200u,true,bytes);
    assert(plan.source_object==(ObjectRef{1u,0x100u}));
    assert(plan.class_signature==0x3224DE76u&&plan.serialized_extent==0x200u);
    assert(plan.source_motion_selector==7u);
    assert(plan.motion_storage_variant==HkpRigidBodyMotionStorageVariant::SourceVariant7);

    bytes[0xD8u]=std::byte{1};
    const auto unsupported=BuildHkpRigidBodySidecarPlan(
        {1u,0x100u},"hkpRigidBody",0x3224DE76u,0x200u,true,bytes);
    assert(unsupported.source_motion_selector==1u);
    assert(!unsupported.motion_storage_variant);

    ThrowsInvalid([&]{(void)BuildHkpRigidBodySidecarPlan(
        {1u,0x100u},"hkpRigidBody",0x3224DE77u,0x200u,true,bytes);});
    ThrowsInvalid([&]{(void)BuildHkpRigidBodySidecarPlan(
        {1u,0x100u},"hkpRigidBody",0x3224DE76u,0x1ffu,false,bytes);});
}
void CylinderMembersAndSnapshotDoNotDispatchFinish() {
    static_assert(std::is_trivially_copyable_v<HkpCylinderShapeSidecarPlan>);
    std::array<std::byte,0x60> bytes{};
    PutBe32(bytes,0u,0x8204AC2Cu); // ignored guest vtable witness
    PutBe32(bytes,0x14u,0x3F800000u);
    PutBe32(bytes,0x18u,0x3E800000u);
    const std::array<std::uint32_t,4> a{0x3F800000u,0x40000000u,0x40400000u,0x3F800000u};
    const std::array<std::uint32_t,4> b{0x40800000u,0x40A00000u,0x40C00000u,0x3F800000u};
    const std::array<std::uint32_t,4> p1{0x3F000000u,0x3E800000u,0x3E000000u,0u};
    const std::array<std::uint32_t,4> p2{0xBF000000u,0xBE800000u,0xBE000000u,0u};
    for(std::size_t i=0;i<4u;++i) {
        PutBe32(bytes,0x20u+i*4u,a[i]);
        PutBe32(bytes,0x30u+i*4u,b[i]);
        PutBe32(bytes,0x40u+i*4u,p1[i]);
        PutBe32(bytes,0x50u+i*4u,p2[i]);
    }
    NativeHavokCylinderFinishState state;
    assert(state.CoefficientBits()==NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    assert(state.CoefficientBits()==0x82004048u);
    const auto plan=BuildHkpCylinderShapeSidecarPlan(
        {1u,0x400u},"hkpCylinderShape",0x3E463C3Au,0x60u,true,bytes,state);
    assert(plan.source_object==(ObjectRef{1u,0x400u}));
    assert(plan.cylinder_radius_bits==0x3F800000u);
    assert(plan.base_radius_factor_bits==0x3E800000u);
    assert(plan.vertex_a_bits==a&&plan.vertex_b_bits==b);
    assert(plan.perpendicular1_bits==p1&&plan.perpendicular2_bits==p2);
    // Building a sidecar is snapshot-only: it must not run the unresolved
    // hkpCylinderShape callback or mutate the shared source global.
    assert(state.CoefficientBits()==NativeHavokCylinderFinishState::kOriginalStaticInitialBits);
    assert(plan.finish_global_coefficient_bits==
           NativeHavokCylinderFinishState::kOriginalStaticInitialBits);

    // Independently compare the recovered scalar helper's binary32 path.
    // This explicit call is not part of Dataset/sidecar construction.
    assert(state.ApplyOriginalCylinderFinish());
    assert(state.CoefficientBits()==0xBC23D480u);
    const auto repeated=BuildHkpCylinderShapeSidecarPlan(
        {1u,0x400u},"hkpCylinderShape",0x3E463C3Au,0x60u,true,bytes,state);
    assert(repeated.finish_global_coefficient_bits==0xBC23D480u);
    assert(state.CoefficientBits()==0xBC23D480u);

    ThrowsInvalid([&]{(void)BuildHkpCylinderShapeSidecarPlan(
        {1u,0x400u},"hkpRigidBody",0x3E463C3Au,0x60u,true,bytes,state);});
    ThrowsInvalid([&]{(void)BuildHkpCylinderShapeSidecarPlan(
        {1u,0x400u},"hkpCylinderShape",0x3E463C3Au,0x5fu,true,
        std::span<const std::byte>(bytes).first(0x5fu),state);});
}
void CylinderGlobalStateHonoursOriginalComparison() {
    NativeHavokCylinderFinishState positive(0x3F800000u);
    assert(!positive.ApplyOriginalCylinderFinish());
    assert(positive.CoefficientBits()==0x3F800000u);
    NativeHavokCylinderFinishState nan(0x7FC12345u);
    assert(!nan.ApplyOriginalCylinderFinish());
    assert(nan.CoefficientBits()==0x7FC12345u);
    NativeHavokCylinderFinishState negative_infinity(0xFF800000u);
    assert(negative_infinity.ApplyOriginalCylinderFinish());
    assert(negative_infinity.CoefficientBits()==0xBC23D480u);
}

void SphereSidecarRequiresExactCataloguedFinishContract() {
    static_assert(std::is_trivially_copyable_v<HkpSphereShapeSidecarPlan>);
    std::array<std::byte,0x20> bytes{};
    // The serialized image retains only opaque source bytes; no host vptr is created.
    PutBe32(bytes,0u,0x820498D4u);
    PutBe32(bytes,0x10u,0x80000000u); // negative zero, preserved as bits
    const auto plan=BuildHkpSphereShapeSidecarPlan(
        {1u,0x800u},"hkpSphereShape",0x0795D9FAu,0x20u,true,bytes);
    assert(plan.source_object==(ObjectRef{1u,0x800u}));
    assert(plan.class_signature==0x0795D9FAu&&plan.serialized_extent==0x20u);
    assert(plan.source_finish_shape_tag==3u);
    assert(plan.serialized_word_10_bits==0x80000000u);

    PutBe32(bytes,0x10u,0x7FC12345u); // preserve a noncanonical NaN payload
    const auto payload=BuildHkpSphereShapeSidecarPlan(
        {1u,0x820u},"hkpSphereShape",0x0795D9FAu,0x20u,true,bytes);
    assert(payload.serialized_word_10_bits==0x7FC12345u);

    ThrowsInvalid([&]{(void)BuildHkpSphereShapeSidecarPlan(
        {1u,0x800u},"hkpSphereShape",0x0795D9FAu,0x1Fu,false,bytes);});
    ThrowsInvalid([&]{(void)BuildHkpSphereShapeSidecarPlan(
        {1u,0x800u},"hkpSphereShape",0x0795D9FBu,0x20u,true,bytes);});
    ThrowsInvalid([&]{(void)BuildHkpSphereShapeSidecarPlan(
        {1u,0x800u},"hkpBoxShape",0x0795D9FAu,0x20u,true,bytes);});
}

}
int main() {
    RigidBodyMotionSidecarIsAnExactExtentPlan();
    CylinderMembersAndSnapshotDoNotDispatchFinish();
    CylinderGlobalStateHonoursOriginalComparison();
    SphereSidecarRequiresExactCataloguedFinishContract();
}
