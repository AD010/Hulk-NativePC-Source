#include "eor_original_texture_mip_ranges.h"
#include "eor_texture_format_info.h"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <set>
namespace hulk::eor::textures {
namespace {
uint64_t Round32(uint64_t n) {return (n+31u)&~uint64_t(31);}
}
void ValidateOriginalMipPayloadRanges(
    std::span<const std::byte> lfxt,
    std::span<const std::byte> stream,
    const OriginalLfxtInlineSection& section,
    const OriginalLfxtMipPlan& plan,
    XenosTextureFormat format,
    std::span<const SourceMipLayout> layouts) {
  const auto info=GetTextureBlockInfo(format);
  if(plan.family!=info.family || plan.levels.empty() ||
     plan.levels.size()!=layouts.size() || layouts.size()>14)
    throw std::invalid_argument("Original USA LFXT mip plan missing/format-family mismatch");
  const bool streamed=plan.levels.front().from_stream_archive;
  if(streamed) {
    const auto first=std::find_if(layouts.begin(),layouts.end(),
        [](const auto& l){return !l.from_stream_archive;});
    const auto count=static_cast<size_t>(first-layouts.begin());
    const auto tail=layouts.subspan(count);
    // Shared storage or a non-zero tile origin distinguishes a packed
    // resident tail from the ordinary independent-level stream layout.
    bool packed=false;
    for(size_t i=0;i<tail.size();++i)
      if(tail[i].source_x_blocks || tail[i].source_y_blocks ||
         (i && tail[i].source_offset==tail[i-1].source_offset))packed=true;
    if(packed) {
      if(!count || tail.size()<2u || info.pixels_per_block!=4u ||
         stream.size()<56u || tail.front().width!=plan.resident_width ||
         tail.front().height!=plan.resident_height)
        throw std::invalid_argument("Invalid original packed streamed BC chain");
      (void)ValidateOriginalTexStreamEnvelope(stream);
      const uint64_t end=stream.size()-52u;
      uint64_t cursor=4u;
      const auto width=layouts.front().width,height=layouts.front().height;
      if(!width || !height || width>8192u || height>8192u)
        throw std::invalid_argument("Invalid packed stream dimensions");
      for(size_t i=0;i<layouts.size();++i) {
        const auto& l=layouts[i];const auto& p=plan.levels[i];
        const auto w=std::max(1u,width>>i),h=std::max(1u,height>>i);
        if(l.width!=w || l.height!=h || p.width!=w || p.height!=h ||
           l.from_stream_archive!=(i<count) || p.from_stream_archive!=(i<count))
          throw std::invalid_argument("Packed stream mip order or extent mismatch");
        if(i>=count)continue;
        const auto pb=Round32((uint64_t(w)+3u)/4u);
        const auto ph=Round32((uint64_t(h)+3u)/4u);
        const auto size=pb*ph*info.bytes_per_block;
        if(l.storage_pitch_blocks!=pb || l.storage_height_blocks!=ph ||
           l.source_x_blocks || l.source_y_blocks ||
           l.tiling!=XenosTileMode::Tiled2D || l.endian!=XenosDataEndian::NoSwap ||
           l.source_offset!=cursor || p.aligned_storage_bytes!=size ||
           cursor>end || size>end-cursor)
          throw std::invalid_argument("Packed high mip allocation invalid");
        cursor+=size;
      }
      if(cursor!=end)throw std::invalid_argument("Packed stream allocation extent mismatch");
      OriginalLfxtMipPlan resident=plan;
      resident.levels.erase(resident.levels.begin(),resident.levels.begin()+static_cast<std::ptrdiff_t>(count));
      ValidateOriginalMipPayloadRanges(lfxt,{},section,resident,format,tail);
      return;
    }
  }
  if(!streamed && layouts.size()>1) {
    // A standalone packed BC tail may share a physical allocation. Prove
    // every used compressed block is distinct, the allocation union is
    // contiguous, and no descriptor bytes can be interpreted as pixels.
    if(info.pixels_per_block!=4 || !stream.empty() || lfxt.size()<52 ||
       section.inline_data_offset>lfxt.size()-52 ||
       section.inline_data_bytes!=lfxt.size()-section.inline_data_offset)
      throw std::invalid_argument("Invalid original packed BC envelope");
    const uint64_t end=lfxt.size()-52;
    uint64_t cursor=section.inline_data_offset;
    uint64_t previous=UINT64_MAX,storage=0;
    std::set<uint64_t> used;
    const auto width=layouts.front().width,height=layouts.front().height;
    if(!width || !height || width>8192u || height>8192u ||
       plan.resident_width!=width || plan.resident_height!=height)
      throw std::invalid_argument("Invalid original packed BC base dimensions");
    for(size_t i=0;i<layouts.size();++i) {
      const auto& l=layouts[i];const auto& p=plan.levels[i];
      const auto w=std::max(1u,width>>i),h=std::max(1u,height>>i);
      const uint32_t bx=(w+3u)/4u,by=(h+3u)/4u;
      const uint64_t size=uint64_t(l.storage_pitch_blocks)*l.storage_height_blocks*info.bytes_per_block;
      if(l.from_stream_archive || p.from_stream_archive || l.width!=w || l.height!=h ||
         p.width!=w || p.height!=h || p.aligned_storage_bytes!=size ||
         l.tiling!=XenosTileMode::Tiled2D || l.endian!=XenosDataEndian::NoSwap ||
         !l.storage_pitch_blocks || !l.storage_height_blocks ||
         l.storage_pitch_blocks>8192u || l.storage_height_blocks>8192u ||
         l.storage_pitch_blocks%32u || l.storage_height_blocks%32u ||
         uint64_t(l.source_x_blocks)+bx>l.storage_pitch_blocks ||
         uint64_t(l.source_y_blocks)+by>l.storage_height_blocks)
        throw std::invalid_argument("Invalid original packed BC mip layout");
      if(l.source_offset!=previous) {
        if(l.source_offset!=cursor || size>end-cursor)
          throw std::invalid_argument("Noncontiguous original packed BC allocations");
        cursor+=size;previous=l.source_offset;storage=size;used.clear();
      } else if(size!=storage)
        throw std::invalid_argument("Inconsistent shared packed BC allocation");
      // Independent levels need no alias set: the native tile mapping is
      // injective within a validated storage rectangle. Track shared tail
      // levels only, including their first level.
      const bool shared=(i>0 && layouts[i-1].source_offset==l.source_offset) ||
          (i+1<layouts.size() && layouts[i+1].source_offset==l.source_offset);
      for(uint32_t y=0;y<by;++y)for(uint32_t x=0;x<bx;++x) {
        const auto offset=OriginalTiled2DOffset(l.source_x_blocks+x,l.source_y_blocks+y,
                                               l.storage_pitch_blocks,info.bytes_per_block);
        if(offset>size || info.bytes_per_block>size-offset ||
           (shared && !used.insert(offset).second))
          throw std::invalid_argument("Original packed BC blocks overlap or escape storage");
      }
    }
    if(cursor!=end)throw std::invalid_argument("Original packed BC allocation extent mismatch");
    return;
  }
  if(streamed) (void)ValidateOriginalTexStreamEnvelope(stream);
  if((streamed ? stream.size()<56 : (!stream.empty() || plan.levels.size()!=1)) || lfxt.size()<52 ||
     section.inline_data_offset>lfxt.size()-52 ||
     section.inline_data_bytes!=lfxt.size()-section.inline_data_offset ||
     section.inline_data_bytes<52)
    throw std::invalid_argument("Incomplete source TexStreams/LFXT mip envelope");
  // All 10 original samples contain 52 excess bytes after the documented
  // aligned mip allocations. Do NOT treat these bytes as texels. Their
  // semantic meaning remains unknown; layouts stay explicit.
  const uint64_t stream_end=streamed ? stream.size()-52 : 0;
  const uint64_t inline_end=lfxt.size()-52;
  uint64_t stream_pos=streamed ? 4u : 0u;
  uint64_t inline_pos=section.inline_data_offset;
  bool seen_inline=false;
  for(size_t i=0;i<layouts.size();++i) {
    const auto& l=layouts[i];
    const auto& original=plan.levels[i];
    if(!original.aligned_storage_bytes ||
       !original.width || !original.height ||
       l.width!=original.width || l.height!=original.height ||
       l.from_stream_archive!=original.from_stream_archive ||
       !ValidTextureTileMode(l.tiling) ||
       !ValidTextureEndian(l.endian))
      throw std::invalid_argument("Unverified original Xbox mip identity/layout");
    const uint64_t block_w=(uint64_t(l.width)+info.pixels_per_block-1)/
                           info.pixels_per_block;
    const uint64_t block_h=(uint64_t(l.height)+info.pixels_per_block-1)/
                           info.pixels_per_block;
    if(l.storage_pitch_blocks!=Round32(block_w) ||
       l.storage_height_blocks!=Round32(block_h) ||
       l.storage_pitch_blocks==0 || l.storage_height_blocks==0 ||
       l.source_x_blocks || l.source_y_blocks ||
       uint64_t(l.storage_pitch_blocks)*l.storage_height_blocks*
               info.bytes_per_block!=original.aligned_storage_bytes)
      throw std::invalid_argument("Xenos mip storage pitch is not the original 32x32 allocation");
    if(original.from_stream_archive) {
      if(seen_inline || l.source_offset!=stream_pos ||
         uint64_t(original.aligned_storage_bytes)>stream_end-stream_pos)
        throw std::invalid_argument("Original Xenos streamed mip offsets not contiguous");
      stream_pos+=original.aligned_storage_bytes;
    } else {
      seen_inline=true;
      if(l.source_offset!=inline_pos ||
         uint64_t(original.aligned_storage_bytes)>inline_end-inline_pos)
        throw std::invalid_argument("Original LFXT resident mip offsets not contiguous");
      inline_pos+=original.aligned_storage_bytes;
    }
  }
  if(stream_pos!=stream_end || inline_pos!=inline_end)
    throw std::invalid_argument("Original USA mip allocations do not consume real data extents");
}
} // namespace hulk::eor::textures
