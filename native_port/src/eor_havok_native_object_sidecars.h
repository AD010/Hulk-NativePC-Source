#pragma once

#include "eor_havok_type_refs.h"
#include "eor_havok_native_class_catalog.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <variant>
#include <vector>

namespace hulk::eor::havok {

class NativeHavokPackfileImage;

// Portable host-side sidecars over authenticated, section-relative serialized
// objects. These plans contain no guest vtable, guest object pointer, PPC
// callback address, or host physics pointer. They do not claim solver readiness.
enum class HkpRigidBodyMotionStorageVariant : std::uint8_t {
    SourceVariant2 = 2, SourceVariant3 = 3, SourceVariant4 = 4,
    SourceVariant5 = 5, SourceVariant6 = 6, SourceVariant7 = 7,
    SourceVariant8 = 8, SourceVariant9 = 9,
};

struct HkpRigidBodySidecarPlan final {
    ObjectRef source_object{}; // section + byte offset, not a guest address
    std::uint32_t class_signature = 0x3224DE76u;
    std::uint32_t serialized_extent = 0x200u;
    // The USA complex finish reads object+0xD8 and maps values 2..9 to eight
    // source motion-storage variants. Keep the raw selector for other values.
    std::uint8_t source_motion_selector = 0;
    std::optional<HkpRigidBodyMotionStorageVariant> motion_storage_variant{};
};

// Source-proven hkpSphereShape finish data. Keep the serialized word opaque:
// the USA initializer writes FPR1 to +0x10, but this plan is not a host hk object.
struct HkpSphereShapeSidecarPlan final {
    ObjectRef source_object{}; // section + byte offset, never a guest pointer
    std::uint32_t class_signature = 0x0795D9FAu;
    std::uint32_t serialized_extent = 0x20u;
    std::uint32_t source_finish_shape_tag = 3u;
    std::uint32_t serialized_word_10_bits = 0;
};

struct HkpCylinderShapeSidecarPlan final {
    ObjectRef source_object{}; // section + byte offset, not a guest address
    std::uint32_t class_signature = 0x3E463C3Au;
    std::uint32_t serialized_extent = 0x60u;

    // USA hkClass members from 0x82049F30:
    // cylRadius +0x14; cylBaseRadiusFactorForHeightFieldCollisions +0x18;
    // vertexA +0x20; vertexB +0x30; perpendicular1 +0x40;
    // perpendicular2 +0x50. Preserve IEEE-754 payload bits exactly.
    std::uint32_t cylinder_radius_bits = 0;
    std::uint32_t base_radius_factor_bits = 0;
    std::array<std::uint32_t,4> vertex_a_bits{};
    std::array<std::uint32_t,4> vertex_b_bits{};
    std::array<std::uint32_t,4> perpendicular1_bits{};
    std::array<std::uint32_t,4> perpendicular2_bits{};

    // Snapshot of the independently tracked source global at plan construction.
    // The authenticated loaded USA PE at VA 0x82E28F90 begins with 0x82004048.
    // Dynamic finish callback ownership is unresolved; construction never mutates it.
    std::uint32_t finish_global_coefficient_bits = 0x82004048u;
};

using NativeHavokObjectSidecarPlan =
    std::variant<HkpRigidBodySidecarPlan,HkpCylinderShapeSidecarPlan,
                 HkpSphereShapeSidecarPlan>;

// The authenticated USA loaded PE image contains 0x82004048 at VA 0x82E28F90
// (negative subnormal). A separate scalar lazy-init helper is modeled below,
// but its dynamic callback ownership for hkpCylinderShape is not yet proven.
class NativeHavokCylinderFinishState final {
public:
    static constexpr std::uint32_t kOriginalStaticInitialBits = 0x82004048u;

    constexpr NativeHavokCylinderFinishState() noexcept = default;
    explicit constexpr NativeHavokCylinderFinishState(
        std::uint32_t coefficient_bits) noexcept
        : coefficient_bits_(coefficient_bits) {}

    [[nodiscard]] constexpr std::uint32_t CoefficientBits() const noexcept {
        return coefficient_bits_;
    }

    // Independently reproduce the recovered scalar helper's binary32 loop.
    // This explicit model is not linked to a proven hkpCylinderShape callback;
    // sidecar construction must never invoke it automatically.
    bool ApplyOriginalCylinderFinish() noexcept {
        const float coefficient = std::bit_cast<float>(coefficient_bits_);
        if (!(coefficient < 0.0f)) return false;

        float value = 0.0f;
        while (static_cast<std::int32_t>(value) == 0) {
            // Force one binary32 rounding per original PPC fadds.
            volatile float rounded = value + 0.01f;
            value = rounded;
            if (!(value < 1.1f)) {
                value = 1.0f;
                break;
            }
        }
        volatile float rounded_result = 1.0f - value;
        coefficient_bits_ = std::bit_cast<std::uint32_t>(
            static_cast<float>(rounded_result));
        return true;
    }

private:
    std::uint32_t coefficient_bits_ = kOriginalStaticInitialBits;
};

namespace native_object_sidecar_detail {
inline std::uint32_t ReadBe32(std::span<const std::byte> bytes,
                              std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4u)
        throw std::out_of_range("Havok sidecar field exceeds verified object extent");
    return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset])) << 24u) |
           (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+1u])) << 16u) |
           (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+2u])) << 8u) |
            std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset+3u]));
}
inline std::uint8_t ReadU8(std::span<const std::byte> bytes,
                           std::size_t offset) {
    if (offset >= bytes.size())
        throw std::out_of_range("Havok sidecar byte exceeds verified object extent");
    return std::to_integer<std::uint8_t>(bytes[offset]);
}
inline std::array<std::uint32_t,4> ReadBeVector4(
    std::span<const std::byte> bytes,std::size_t offset) {
    return {ReadBe32(bytes,offset),ReadBe32(bytes,offset+4u),
            ReadBe32(bytes,offset+8u),ReadBe32(bytes,offset+12u)};
}
} // namespace native_object_sidecar_detail

[[nodiscard]] inline HkpRigidBodySidecarPlan BuildHkpRigidBodySidecarPlan(
    ObjectRef source_object,std::string_view type_name,
    std::uint32_t class_signature,std::uint32_t serialized_size,
    bool extent_verified,std::span<const std::byte> serialized) {
    using namespace native_object_sidecar_detail;
    if (type_name != "hkpRigidBody" || class_signature != 0x3224DE76u ||
        !extent_verified || serialized_size != 0x200u || serialized.size() != 0x200u)
        throw std::invalid_argument("Havok sidecar requires an exact verified USA class extent");
    HkpRigidBodySidecarPlan plan{};
    plan.source_object = source_object;
    plan.source_motion_selector = ReadU8(serialized,0xD8u);
    if (plan.source_motion_selector >= 2u && plan.source_motion_selector <= 9u)
        plan.motion_storage_variant =
            static_cast<HkpRigidBodyMotionStorageVariant>(plan.source_motion_selector);
    return plan;
}

[[nodiscard]] inline HkpSphereShapeSidecarPlan BuildHkpSphereShapeSidecarPlan(
    ObjectRef source_object,std::string_view type_name,
    std::uint32_t class_signature,std::uint32_t serialized_size,
    bool extent_verified,std::span<const std::byte> serialized) {
    using namespace native_object_sidecar_detail;
    const auto* descriptor=FindNativeHavokSerializedClass(type_name,class_signature);
    const auto* finish=FindNativeHavokOriginalFinishMetadata(type_name,class_signature);
    if (type_name != "hkpSphereShape" || class_signature != 0x0795D9FAu ||
        !extent_verified || serialized_size != 0x20u || serialized.size() != 0x20u ||
        !descriptor || descriptor->serialized_size != 0x20u || !finish ||
        finish->disposition != NativeHavokFinishDisposition::OriginalSimpleContractVerified ||
        !finish->writes_shape_tag || finish->shape_tag != 3u)
        throw std::invalid_argument("Havok sphere sidecar requires the exact verified USA finish contract");
    HkpSphereShapeSidecarPlan plan{};
    plan.source_object = source_object;
    plan.source_finish_shape_tag = finish->shape_tag;
    // This is the raw serialized word at the source initializer's +0x10
    // scalar slot. Preserve its IEEE-754 bits; do not turn it into a host float.
    plan.serialized_word_10_bits = ReadBe32(serialized,0x10u);
    return plan;
}

[[nodiscard]] inline HkpCylinderShapeSidecarPlan BuildHkpCylinderShapeSidecarPlan(
    ObjectRef source_object,std::string_view type_name,
    std::uint32_t class_signature,std::uint32_t serialized_size,
    bool extent_verified,std::span<const std::byte> serialized,
    NativeHavokCylinderFinishState& finish_state) {
    using namespace native_object_sidecar_detail;
    if (type_name != "hkpCylinderShape" || class_signature != 0x3E463C3Au ||
        !extent_verified || serialized_size != 0x60u || serialized.size() != 0x60u)
        throw std::invalid_argument("Havok sidecar requires an exact verified USA class extent");
    HkpCylinderShapeSidecarPlan plan{};
    plan.source_object = source_object;
    plan.cylinder_radius_bits = ReadBe32(serialized,0x14u);
    plan.base_radius_factor_bits = ReadBe32(serialized,0x18u);
    plan.vertex_a_bits = ReadBeVector4(serialized,0x20u);
    plan.vertex_b_bits = ReadBeVector4(serialized,0x30u);
    plan.perpendicular1_bits = ReadBeVector4(serialized,0x40u);
    plan.perpendicular2_bits = ReadBeVector4(serialized,0x50u);
    // Snapshot only. The generic finish thunk's vtable/context callback
    // ownership remains unresolved; reading this serialized cylinder must not
    // advance the shared source finish-global state.
    plan.finish_global_coefficient_bits = finish_state.CoefficientBits();
    return plan;
}

[[nodiscard]] std::vector<NativeHavokObjectSidecarPlan>
BuildNativeHavokObjectSidecarPlans(
    const NativeHavokPackfileImage& image,
    NativeHavokCylinderFinishState& cylinder_finish_state);

} // namespace hulk::eor::havok
