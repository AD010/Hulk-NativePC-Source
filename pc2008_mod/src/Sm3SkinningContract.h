#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulkpc::sm3 {
// HSM3GEO1 stores normalized UBYTE4 weights and unnormalized UBYTE4
// indices as float4 lanes. This is a source-data contract, not a bone
// transform producer or a claim that the native PC shader is equivalent.
inline constexpr unsigned NoSkinLane = 0xffffffffu;
enum class SourceSkinning { Invalid, Rigid, UnboundWeights, ImplicitSingle, Explicit };
inline SourceSkinning CheckSourceSkinning(std::span<const uint8_t> bytes,
    unsigned vertices, unsigned stride, unsigned paletteCount,
    unsigned weightOffset, unsigned indexOffset) noexcept {
    if (!vertices || !stride || bytes.size() / stride != vertices ||
        bytes.size() % stride || paletteCount > 31) return SourceSkinning::Invalid;
    const bool hasWeights = weightOffset != NoSkinLane;
    const bool hasIndices = indexOffset != NoSkinLane;
    if (hasWeights != hasIndices) return SourceSkinning::Invalid;
    if (!hasWeights) return !paletteCount ? SourceSkinning::Rigid :
        paletteCount == 1 ? SourceSkinning::ImplicitSingle : SourceSkinning::Invalid;
    if (stride < 16 || weightOffset > stride - 16 || indexOffset > stride - 16 ||
        weightOffset % 4 || indexOffset % 4 ||
        (weightOffset <= indexOffset ? indexOffset-weightOffset : weightOffset-indexOffset) < 16)
        return SourceSkinning::Invalid;
    // 23 authenticated source meshes have both lanes but no palette.
    // Preserve existing rigid loading; never infer a bone binding for them.
    if (!paletteCount) return SourceSkinning::UnboundWeights;
    const auto lane = [](const uint8_t* p) noexcept {
        return std::bit_cast<float>(uint32_t(p[0]) | (uint32_t(p[1])<<8) |
            (uint32_t(p[2])<<16) | (uint32_t(p[3])<<24));
    };
    for (unsigned i=0; i<vertices; ++i) {
        const auto* p=bytes.data()+size_t(i)*stride;
        unsigned sum=0;
        for (unsigned j=0; j<4; ++j) {
            const float w=lane(p+weightOffset+4*j), k=lane(p+indexOffset+4*j);
            // Ordered comparisons also reject NaN before integer conversion.
            if (!(w>=0.0f && w<=1.0f && k>=0.0f && k<float(paletteCount)))
                return SourceSkinning::Invalid;
            const unsigned q=static_cast<unsigned>(w*255.0f+0.5f);
            if (w!=float(q)/255.0f || k!=float(static_cast<unsigned>(k)))
                return SourceSkinning::Invalid;
            sum+=q;
        }
        if (sum!=255) return SourceSkinning::Invalid;
    }
    return SourceSkinning::Explicit;
}
}
