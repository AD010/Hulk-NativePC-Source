#include "Sm3RigidGeometryGate.h"
#include <cassert>
#include <cstdint>
using namespace hulkpc::sm3;
int main() {
    constexpr RigidIndexedDrawContract validDraw{
        true, true, 0, 0, 0, 1, 3
    };
    assert(AllowsRigidIndexedDraw(validDraw));

    auto invalidDraw = validDraw;
    invalidDraw.indexed = false;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.triangle_list = false;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.base_vertex = -1;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.base_vertex = 1;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.min_vertex = 1;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.start_index = 1;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.triangle_count = 0;
    assert(!AllowsRigidIndexedDraw(invalidDraw));
    invalidDraw = validDraw;
    invalidDraw.vertex_count = 0;
    assert(!AllowsRigidIndexedDraw(invalidDraw));

    assert(AllowsRigidGeometryReplacement(kRequiredRigidGeometryEvidence));
    assert(AllowsRigidGeometryReplacement(kRequiredRigidGeometryEvidence | 0x80000000u));
    for (std::uint32_t bit=1u;bit<=RigidOriginalPcMeshHasNoBones;bit<<=1u)
        assert(!AllowsRigidGeometryReplacement(kRequiredRigidGeometryEvidence & ~bit));
    assert(!AllowsRigidGeometryReplacement(0));
    assert(!AllowsRigidGeometryReplacement(RigidTriangleList|RigidZeroBaseAndMin));
    return 0;
}
