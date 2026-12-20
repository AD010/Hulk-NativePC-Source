#include "Sm3RigidGeometryGate.h"
#include <cassert>
#include <cstdint>
using namespace hulkpc::sm3;
int main() {
    assert(AllowsRigidGeometryReplacement(kRequiredRigidGeometryEvidence));
    assert(AllowsRigidGeometryReplacement(kRequiredRigidGeometryEvidence | 0x80000000u));
    for (std::uint32_t bit=1u;bit<=RigidOriginalPcMeshHasNoBones;bit<<=1u)
        assert(!AllowsRigidGeometryReplacement(kRequiredRigidGeometryEvidence & ~bit));
    assert(!AllowsRigidGeometryReplacement(0));
    assert(!AllowsRigidGeometryReplacement(RigidTriangleList|RigidZeroBaseAndMin));
    return 0;
}
