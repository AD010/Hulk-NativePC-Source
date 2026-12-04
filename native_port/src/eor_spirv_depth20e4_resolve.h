#pragma once
#include <cstdint>
#include <initializer_list>
#include <vector>
namespace hulk::eor::gpu {
// A sampled D32S8 snapshot stores exact guest 20e4 depth multiplied by
// 1/2. Restore the guest value to an R32_FLOAT color attachment, without
// filtering, stencil modification or UNORM conversion. One texel per
// framebuffer pixel; source and destination extents must match.
inline std::vector<uint32_t> BuildDepth20e4ResolveSpirv() {
  using W=std::vector<uint32_t>;
  W w{0x07230203u,0x00010000u,0u,29u,0u};
  const auto e=[&](uint32_t op,std::initializer_list<uint32_t> a) {
    w.push_back((uint32_t(a.size()+1u)<<16u)|op);w.insert(w.end(),a.begin(),a.end());
  };
  e(17,{1}); // Shader
  e(14,{0,1}); // Logical GLSL450
  e(15,{4,1,0x6e69616d,0,15,16}); // Fragment main
  e(16,{1,7}); // OriginUpperLeft
  // Diligent's pinned SPIRV-Cross reflection requires a source record.
  // Engine-generated, non-HLSL interface; no embedded source text or file ID.
  e(3,{2,450}); // OpSource GLSL 450
  e(5,{14,0x72756f53,0x00006563}); // Source
  e(71,{14,34,0});e(71,{14,33,0}); // set=0, binding=0
  e(71,{15,11,15}); // FragCoord
  e(71,{16,30,0}); // output location 0
  e(19,{2}); // void
  e(22,{3,32}); // float
  e(23,{4,3,4}); // float4
  e(23,{5,3,2}); // float2
  e(21,{6,32,1}); // int
  e(23,{7,6,2}); // int2
  e(25,{8,3,1,0,0,0,1,0}); // texture2D<float> sampled, unknown format
  e(32,{9,0,8}); // ptr UniformConstant image
  e(32,{10,1,4}); // ptr Input float4
  e(32,{11,3,3}); // ptr Output float
  e(33,{12,2}); // function type
  e(43,{6,13,0}); // LOD zero
  e(43,{3,17,0x40000000}); // 2.0
  e(59,{9,14,0});e(59,{10,15,1});e(59,{11,16,3});
  e(54,{2,1,0,12});e(248,{18});
  e(61,{4,19,15}); // load FragCoord
  e(79,{5,20,19,19,0,1}); // xy
  e(110,{7,21,20}); // convert float to signed integer
  e(61,{8,22,14}); // load texture
  e(95,{4,23,22,21,2,13}); // texelFetch(..., lod=0)
  e(81,{3,24,23,0}); // depth in R
  e(133,{3,25,24,17}); // restore guest depth
  e(62,{16,25});e(253,{});e(56,{});
  return w;
}
} // namespace hulk::eor::gpu
