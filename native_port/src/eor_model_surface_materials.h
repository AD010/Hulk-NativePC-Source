#pragma once
// Indexed Xbox/PC texture references for EVERY original EoR model surface.
#include "eor_model_surfaces.h"
#include "eor_model_material_refs.h"
#include "eor_native_model_types.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace hulk::eor::model {
remove surface typestd::vector<SurfaceMaterials> AllSurfaceMaterialCandidates(
 std::span<const std::byte> original_model,const Index& matching_platform_index);
}
