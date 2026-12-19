#pragma once
#include <array>
#include <cstdint>
#include <string_view>
namespace hulk::eor::havok {
// Original USA Havok 5.1 class signatures and serialized guest extents,
// recovered from the mapped class/typeinfo table. These are NOT native C++
// sizeof values, host vtables, constructors or destruction instructions.
struct NativeHavokSerializedClass {
    std::string_view name;
    std::uint32_t signature;
    std::uint32_t serialized_size;
};
inline constexpr std::array<NativeHavokSerializedClass,18>
kNativeHavokSerializedClasses{{
    {"hkpBoxShape",0x3444D2D5u,0x30u},
    {"hkpCapsuleShape",0xDD0B1FD3u,0x40u},
    {"hkpConstraintInstance",0x2033B565u,0x2Cu},
    {"hkpConvexTransformShape",0x99DA124Bu,0x60u},
    {"hkpConvexTranslateShape",0x5B8BC234u,0x30u},
    {"hkpConvexVerticesShape",0xF65B406Au,0x60u},
    {"hkpCylinderShape",0x3E463C3Au,0x60u},
    {"hkpLimitedHingeConstraintData",0xD3AFEE7Au,0xE0u},
    {"hkpMoppBvTreeShape",0xDBBA3C29u,0x40u},
    {"hkpMoppCode",0xBD097996u,0x30u},
    {"hkpPhysicsData",0xC2A461E4u,0x18u},
    {"hkpPhysicsSystem",0x1B58F0EFu,0x44u},
    {"hkpRagdollConstraintData",0x802F9DFDu,0x140u},
    {"hkpRigidBody",0x3224DE76u,0x200u},
    {"hkpSimpleMeshShape",0x9040D7BAu,0x44u},
    {"hkpSphereShape",0x0795D9FAu,0x20u},
    {"hkpStorageExtendedMeshShape",0x60233CA1u,0xE0u},
    {"hkpStorageExtendedMeshShapeMeshSubpartStorage",0x3B2F0B51u,0x50u},
}};
inline const NativeHavokSerializedClass* FindNativeHavokSerializedClass(
    std::string_view name,std::uint32_t signature) noexcept {
    for(const auto& entry:kNativeHavokSerializedClasses)
        if(entry.name==name&&entry.signature==signature)return &entry;
    return nullptr;
}
} // namespace hulk::eor::havok
