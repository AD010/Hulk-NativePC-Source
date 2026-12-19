#pragma once
// Original Hulk EoR model -> texture resource ID candidates (no guest runtime).
// Correlation with the indexed resource is NOT proof of a live sampler binding.
#include "eor_archive.h"
#include "eor_native_model_types.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
namespace hulk::eor::model {
remove candidate structstd::vector<TextureReferenceCandidate> FirstSurfaceTextureCandidates(
    std::span<const std::byte> original_model,
    const Index& matching_platform_index);
}  // namespace hulk::eor::model
