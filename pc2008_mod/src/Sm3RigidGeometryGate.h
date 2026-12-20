#pragma once
#include <cstdint>
namespace hulkpc::sm3 {
enum RigidGeometryEvidence : std::uint32_t {
    RigidTriangleList         = 1u << 0,
    RigidZeroBaseAndMin       = 1u << 1,
    RigidUniqueLiveOwner      = 1u << 2,
    RigidOwnerStillValid      = 1u << 3,
    RigidPcSurfaceCrosswalk   = 1u << 4,
    RigidPcMeshCrosswalk      = 1u << 5,
    RigidCrosswalksAgree      = 1u << 6,
    RigidFactoryWitness       = 1u << 7,
    RigidPcMaterialSnapshot   = 1u << 8,
    RigidPcRouteSnapshot      = 1u << 9,
    RigidXboxRecordIsRigid    = 1u << 10,
    RigidPcVertexInputMatches = 1u << 11,
    RigidOriginalPcMeshHasNoBones = 1u << 12,
};
inline constexpr std::uint32_t kRequiredRigidGeometryEvidence =
    RigidTriangleList | RigidZeroBaseAndMin | RigidUniqueLiveOwner |
    RigidOwnerStillValid | RigidPcSurfaceCrosswalk | RigidPcMeshCrosswalk |
    RigidCrosswalksAgree | RigidFactoryWitness | RigidPcMaterialSnapshot |
    RigidPcRouteSnapshot | RigidXboxRecordIsRigid | RigidPcVertexInputMatches |
    RigidOriginalPcMeshHasNoBones;
[[nodiscard]] constexpr bool AllowsRigidGeometryReplacement(
    std::uint32_t evidence) noexcept {
    return (evidence & kRequiredRigidGeometryEvidence) ==
           kRequiredRigidGeometryEvidence;
}
} // namespace hulkpc::sm3
