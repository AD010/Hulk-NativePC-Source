#include "eor_havok_native_object_sidecars.h"
#include "eor_havok_native_packfile_image.h"

namespace hulk::eor::havok {

std::vector<NativeHavokObjectSidecarPlan> BuildNativeHavokObjectSidecarPlans(
    const NativeHavokPackfileImage& image,
    NativeHavokCylinderFinishState& cylinder_finish_state) {
    std::vector<NativeHavokObjectSidecarPlan> plans;
    for (const auto& object : image.Objects()) {
        if (object.type_name == "hkpRigidBody") {
            const auto data = image.ObjectData(object.serialized);
            plans.emplace_back(BuildHkpRigidBodySidecarPlan(
                object.serialized,object.type_name,object.class_signature,
                object.serialized_size,object.extent_verified,data));
        } else if (object.type_name == "hkpSphereShape") {
            const auto data = image.ObjectData(object.serialized);
            plans.emplace_back(BuildHkpSphereShapeSidecarPlan(
                object.serialized,object.type_name,object.class_signature,
                object.serialized_size,object.extent_verified,data));
        } else if (object.type_name == "hkpCylinderShape") {
            const auto data = image.ObjectData(object.serialized);
            plans.emplace_back(BuildHkpCylinderShapeSidecarPlan(
                object.serialized,object.type_name,object.class_signature,
                object.serialized_size,object.extent_verified,data,
                cylinder_finish_state));
        }
    }
    return plans;
}

} // namespace hulk::eor::havok
