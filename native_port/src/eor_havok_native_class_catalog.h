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
// Recovered from USA checkpoint #226. These are semantic descriptions of
// the ORIGINAL serialized finish routine, never host vtables or native
// constructor callbacks. OriginalComplexContractPending classes must not be exposed as
// solver-ready objects.
enum class NativeHavokFinishDisposition : std::uint8_t {
    OriginalSimpleContractVerified,
    OriginalComplexContractPending,
};
struct NativeHavokOriginalFinishMetadata {
    std::string_view name;
    std::uint32_t signature;
    NativeHavokFinishDisposition disposition;
    bool writes_shape_tag;
    std::uint32_t shape_tag;
    // Byte offset of the original secondary member, not its guest vtable value.
    std::uint32_t secondary_member_offset;
    bool writes_ragdoll_finish_flag;
    std::uint32_t ragdoll_flag_offset;
    std::uint8_t ragdoll_finished_value;
};
inline constexpr std::array<NativeHavokOriginalFinishMetadata,18>
kNativeHavokOriginalFinishMetadata{{
    {"hkpBoxShape",0x3444D2D5u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,true,6u,0u,false,0u,0u},
    {"hkpCapsuleShape",0xDD0B1FD3u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,true,7u,0u,false,0u,0u},
    {"hkpConstraintInstance",0x2033B565u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,false,0u,0u},
    {"hkpConvexTransformShape",0x99DA124Bu,NativeHavokFinishDisposition::OriginalSimpleContractVerified,true,14u,20u,false,0u,0u},
    {"hkpConvexTranslateShape",0x5B8BC234u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,true,13u,20u,false,0u,0u},
    {"hkpConvexVerticesShape",0xF65B406Au,NativeHavokFinishDisposition::OriginalSimpleContractVerified,true,8u,0u,false,0u,0u},
    {"hkpCylinderShape",0x3E463C3Au,NativeHavokFinishDisposition::OriginalComplexContractPending,false,0u,0u,false,0u,0u},
    {"hkpLimitedHingeConstraintData",0xD3AFEE7Au,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,false,0u,0u},
    {"hkpMoppBvTreeShape",0xDBBA3C29u,NativeHavokFinishDisposition::OriginalComplexContractPending,false,0u,0u,false,0u,0u},
    {"hkpMoppCode",0xBD097996u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,false,0u,0u},
    {"hkpPhysicsData",0xC2A461E4u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,false,0u,0u},
    {"hkpPhysicsSystem",0x1B58F0EFu,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,false,0u,0u},
    {"hkpRagdollConstraintData",0x802F9DFDu,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,true,0x116u,0x38u},
    {"hkpRigidBody",0x3224DE76u,NativeHavokFinishDisposition::OriginalComplexContractPending,false,0u,0u,false,0u,0u},
    {"hkpSimpleMeshShape",0x9040D7BAu,NativeHavokFinishDisposition::OriginalSimpleContractVerified,true,20u,16u,false,0u,0u},
    // RTTI/vftable identity is verified; CP374-CP376 code bytes were misaddressed via PE RVA offsets.
    {"hkpSphereShape",0x0795D9FAu,NativeHavokFinishDisposition::OriginalComplexContractPending,false,0u,0u,false,0u,0u},
    {"hkpStorageExtendedMeshShape",0x60233CA1u,NativeHavokFinishDisposition::OriginalComplexContractPending,false,0u,0u,false,0u,0u},
    {"hkpStorageExtendedMeshShapeMeshSubpartStorage",0x3B2F0B51u,NativeHavokFinishDisposition::OriginalSimpleContractVerified,false,0u,0u,false,0u,0u},
}};
inline const NativeHavokOriginalFinishMetadata* FindNativeHavokOriginalFinishMetadata(
    std::string_view name,std::uint32_t signature) noexcept {
    for(const auto& entry:kNativeHavokOriginalFinishMetadata)
        if(entry.name==name&&entry.signature==signature)return &entry;
    return nullptr;
}
} // namespace hulk::eor::havok
