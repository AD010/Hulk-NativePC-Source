#pragma once
#include <cstdint>
namespace hulkpc::sm3 {
struct RigidIndexedDrawContract {
    bool indexed = false;
    bool triangle_list = false;
    std::int32_t base_vertex = 0;
    std::uint32_t min_vertex = 0;
    std::uint32_t start_index = 0;
    std::uint32_t triangle_count = 0;
    std::uint32_t vertex_count = 0;
};
[[nodiscard]] constexpr bool AllowsRigidIndexedDraw(
    const RigidIndexedDrawContract& draw) noexcept {
    return draw.indexed && draw.triangle_list && draw.base_vertex == 0 &&
           draw.min_vertex == 0 && draw.start_index == 0 &&
           draw.triangle_count != 0 && draw.vertex_count != 0;
}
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
