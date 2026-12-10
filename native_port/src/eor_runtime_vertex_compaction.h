#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>
#include <stdexcept>
#include <vector>

namespace hulk::eor::gpu::live {
// DrawVertices already defines a strictly increasing effective sequence.
// Generate its exact owner and compact-index arrays directly, without
// sorting or reinterpreting the original start vertex as a buffer offset.
inline std::vector<uint32_t> LinearRuntimeIndices(uint32_t first,uint32_t count,
    std::vector<uint32_t>& indices) {
  if(!count || count>1048576u || uint64_t(first)+count>uint64_t(UINT32_MAX)+1u)
    throw std::invalid_argument("Invalid original transient linear vertex range");
  std::vector<uint32_t> owners(count);
  indices.resize(count);
  for(uint32_t i=0;i<count;++i) {
    owners[i]=first+i;
    indices[i]=i;
  }
  return owners;
}
// Compact exact effective indices. Keep the source order of unique
// vertices stable across Draws, without decoding unused vertex holes.
// The scalar vertex ABI rejects VertexIndex builtins before calling this.
inline std::vector<uint32_t> CompactRuntimeIndices(std::vector<uint32_t>& indices) {
  if(indices.empty() || indices.size()>1048576u)
    throw std::invalid_argument("Invalid original transient index sequence");
  // Nonindexed DrawVertices and monotonically ordered indexed streams
  // already provide ascending owners. Compact in one pass, with no rank
  // table, sorting or per-index binary search. No reordering of Draws or
  // effective indices; repeated values retain their exact multiplicity.
  if(std::is_sorted(indices.begin(),indices.end())) {
    std::vector<uint32_t> owners;
    owners.reserve(indices.size());
    for(auto& index:indices) {
      if(owners.empty() || owners.back()!=index)owners.push_back(index);
      index=static_cast<uint32_t>(owners.size()-1u);
    }
    return owners;
  }
  // Dense dynamic geometry (including repeated triangle indices) needs
  // only a bounded direct rank table. Preserve the same ascending owners
  // and index order as the sparse sort path. The 64-bit range calculation
  // also handles effective indices near UINT32_MAX without wraparound.
  const auto [minimum,maximum]=std::minmax_element(indices.begin(),indices.end());
  const uint32_t first=*minimum;
  const uint64_t range=uint64_t(*maximum)-first+1u;
  if(range<=indices.size()) {
    std::vector<uint32_t> ranks(static_cast<size_t>(range),UINT32_MAX);
    size_t count=0;
    for(const auto index:indices) {
      auto& rank=ranks[index-first];
      if(rank==UINT32_MAX) {rank=0;++count;}
    }
    std::vector<uint32_t> owners;
    owners.reserve(count);
    for(size_t i=0;i<ranks.size();++i) {
      if(ranks[i]==UINT32_MAX)continue;
      ranks[i]=static_cast<uint32_t>(owners.size());
      owners.push_back(first+static_cast<uint32_t>(i));
    }
    for(auto& index:indices)index=ranks[index-first];
    return owners;
  }
  auto owners=indices;
  std::sort(owners.begin(),owners.end());
  owners.erase(std::unique(owners.begin(),owners.end()),owners.end());
  const uint64_t span=uint64_t(owners.back())-owners.front()+1u;
  if(span==owners.size()) {
    const auto contiguous_first=owners.front();
    for(auto& i:indices)i-=contiguous_first;
  } else {
    for(auto& i:indices)
      i=static_cast<uint32_t>(std::lower_bound(owners.begin(),owners.end(),i)-owners.begin());
  }
  return owners;
}
// A dense referenced range can be decoded directly from the immutable
// per-Present source snapshot. Sparse geometry still gathers only the
// vertices actually used by this Draw.
inline std::optional<std::span<const std::byte>> ContiguousRuntimeVertexBytes(
    std::span<const std::byte> allocation,uint32_t offset,uint32_t length,
    uint32_t stride,std::span<const uint32_t> owners) {
  if(!stride || stride>192u || stride%4u || owners.empty() ||
     owners.size()>1048576u || uint64_t(offset)+length>allocation.size() ||
     uint64_t(owners.size())*stride>SIZE_MAX)
    throw std::invalid_argument("Invalid original transient stream range");
  if(!std::is_sorted(owners.begin(),owners.end()) ||
     std::adjacent_find(owners.begin(),owners.end())!=owners.end() ||
     uint64_t(owners.back()+uint64_t{1})*stride>length)
    throw std::invalid_argument("Original transient vertex outside stream");
  const auto first=owners.front();
  if(uint64_t(owners.back())-first+1u!=owners.size())return std::nullopt;
  const size_t begin=size_t(offset)+size_t(first)*stride;
  return allocation.subspan(begin,owners.size()*stride);
}
inline std::vector<std::byte> GatherRuntimeVertexBytes(
    std::span<const std::byte> allocation,uint32_t offset,uint32_t length,
    uint32_t stride,std::span<const uint32_t> owners) {
  if(const auto range=ContiguousRuntimeVertexBytes(allocation,offset,length,stride,owners))
    return {range->begin(),range->end()};
  std::vector<std::byte> output(owners.size()*stride);
  for(size_t i=0;i<owners.size();++i)
    std::copy_n(allocation.data()+size_t(offset)+size_t(owners[i])*stride,
                stride,output.data()+i*stride);
  return output;
}
// Static USA declaration at 8206af98, passed to the original XDK
// declaration creator from 8263aee0 and 8263b048, contains NORMAL0
// FLOAT3 (offset 16, packed type 002a23b9). The scalar bank supplies
// uint4 to a float4 bitcast; a decoded FLOAT3 must use the existing
// (x,y,z,1) expansion, not numeric uint conversion or SNORM8 decoding.
// Float3/Float4 live declarations are also admissible for either semantic
// when the actual shader proves the uint4 -> float4 bitcast. Packed formats
// still require separate conversion witnesses. D3DCOLOR 0x182886 is
// an original USA declaration type (table 82E2FCE0); RuntimeAttribute
// decodes its BE A,R,G,B bytes to unsigned normalized R,G,B,A. NORMAL or
// TANGENT is determined independently by the live declaration's usage,
// not the format name. Admit that decoded float4 only for the actual
// scalar shader's proven uint4 -> float4 bitcast. No signed remapping,
// second gamma conversion, or raw packed integer is implied.
inline constexpr bool VerifiedRuntimeNormalTangentBits(
    uint32_t location,uint32_t shader_components,uint32_t packed_type,
    uint32_t source_components,bool shader_float_bitcast=false) noexcept {
  if(shader_components!=4u || (location!=1u && location!=2u))return false;
  return (packed_type==0x1a2186u && source_components==4u) ||
         (location==1u && packed_type==0x2a23b9u && source_components==3u) ||
         (shader_float_bitcast && ((packed_type==0x2a23b9u && source_components==3u) ||
                                   ((packed_type==0x1a23a6u || packed_type==0x182886u) &&
                                    source_components==4u)));
}
// The original scalar normal/tangent ABI uses asfloat(uint4) when
// R11G11B10 packing is disabled. Preserve IEEE bits, never numeric casts.
// Blend indices are instead actual integer components (0..255).
inline std::array<uint32_t,4> RuntimeFloatAttributeBits(
    const std::array<float,4>& value) noexcept {
  return {std::bit_cast<uint32_t>(value[0]),std::bit_cast<uint32_t>(value[1]),
          std::bit_cast<uint32_t>(value[2]),std::bit_cast<uint32_t>(value[3])};
}
} // namespace hulk::eor::gpu::live
