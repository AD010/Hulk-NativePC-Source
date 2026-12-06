#include "../native_port/src/eor_original_texture_gpu_layout.h"
#include <cassert>
#include <algorithm>
#include <cmath>
#include <bit>
#include "../native_port/src/eor_original_texture_mip_ranges.h"
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
using namespace hulk::eor::textures;
namespace {
void Put32(std::vector<std::byte>& v,size_t at,uint32_t n) {
  for(size_t i=0;i<4;++i)
    v[at+i]=std::byte(n>>(24-8*i));
}
void Trailer(std::vector<std::byte>& v,uint32_t fmt,uint32_t w,uint32_t h) {
  const size_t base=v.size()-52;
  Put32(v,base,3);Put32(v,base+4,1);
  Put32(v,base+20,0xffff0000u);Put32(v,base+24,0xffff0000u);
  Put32(v,base+32,fmt);
  Put32(v,base+36,(w-1)|((h-1)<<13));
  Put32(v,base+40,fmt==0x1d?0xd11:fmt==0x06?0xc14:0xd10);
}
template<typename F> void Reject(F&& f) {
  bool threw=false;try{f();}catch(const std::invalid_argument&){threw=true;}
  assert(threw);
}
void Case(uint32_t fmt,uint32_t block,
          uint32_t rw,uint32_t rh,
          const std::vector<OriginalLfxtMipLevel>& levels) {
  assert(block==((fmt==0x13 || fmt==0x14)?16u:fmt==0x06?4u:8u));
  uint64_t stream_bytes=0,inline_bytes=0;
  for(const auto& l:levels)(l.from_stream_archive?stream_bytes:inline_bytes)+=
      l.aligned_storage_bytes;
  const size_t offset=120;
  std::vector<std::byte> lfxt(offset+inline_bytes+52);
  std::vector<std::byte> stream(4+stream_bytes+52);
  Put32(stream,0,static_cast<uint32_t>(stream.size()-4));
  Trailer(lfxt,fmt,rw,rh);
  Trailer(stream,fmt,levels.front().width,levels.front().height);
  OriginalLfxtInlineSection section{};
  section.inline_data_offset=offset;
  section.inline_data_bytes=inline_bytes+52;
  OriginalLfxtStreamTable table{};
  for(const auto& l:levels)if(l.from_stream_archive)
      table.levels.push_back({l.aligned_storage_bytes,1.0f});
  OriginalLfxtMipPlan plan{};
  plan.family=fmt==0x12?OriginalLfxtStorageFamily::BC_8ByteBlock:
              (fmt==0x13 || fmt==0x14)?OriginalLfxtStorageFamily::BC_16ByteBlock:
              fmt==0x06?OriginalLfxtStorageFamily::Texel_4Byte:
                        OriginalLfxtStorageFamily::Texel_8Byte;
  plan.resident_width=rw;plan.resident_height=rh;plan.levels=levels;
  const auto verified=DecodeOriginalXboxGpuMips(lfxt,stream,section,table,plan);
  assert(verified && verified->layouts.size()==levels.size());
  // Uncompressed 0x06/0x1D mips are 1 pixel per GPU storage unit, unlike
  // BC1/BC3 whose 4x4 blocks are 8/16 bytes. Incorrect RGBA8 decoding
  // previously undercounted a 1024x1024 source level by 16x.
  if (fmt==0x06) {
    assert(verified->format==XenosTextureFormat::RGBA8);
    assert(verified->layouts[0].storage_pitch_blocks==1024);
    assert(verified->layouts[0].storage_height_blocks==1024);
    assert(uint64_t(verified->layouts[0].storage_pitch_blocks) *
           verified->layouts[0].storage_height_blocks * 4u ==
           levels[0].aligned_storage_bytes);
  }
  if (fmt==0x1d) {
    assert(verified->format==XenosTextureFormat::RGBA16F);
    assert(verified->layouts[0].storage_pitch_blocks==1024);
  }
  assert(verified->layouts[0].source_offset==4 &&
         verified->layouts[0].tiling==XenosTileMode::Tiled2D &&
         verified->layouts[0].endian==XenosDataEndian::NoSwap);
  assert(verified->layouts.back().source_offset>=offset);
  if(fmt==0x13)assert(verified->format==XenosTextureFormat::BC2);
  auto bad=stream;Put32(bad,bad.size()-52+32,fmt==0x13?0x14:0x13);
  assert(!DecodeOriginalXboxGpuMips(lfxt,bad,section,table,plan));
  bad=stream;Put32(bad,bad.size()-52+36,0);
  assert(!DecodeOriginalXboxGpuMips(lfxt,bad,section,table,plan));
  bad=stream;bad[bad.size()-52]=std::byte{1};
  assert(!DecodeOriginalXboxGpuMips(lfxt,bad,section,table,plan));
  bad=stream;bad.push_back(std::byte{0});
  Put32(bad,0,static_cast<uint32_t>(bad.size()-4));
  assert(!DecodeOriginalXboxGpuMips(lfxt,bad,section,table,plan));
  bad=stream;Put32(bad,0,1);
  Reject([&]{(void)DecodeOriginalXboxGpuMips(lfxt,bad,section,table,plan);});
}
void CheckStandalone() {
  constexpr char name[]="Atlas";
  constexpr uint32_t width=64,height=32,extent=width*height*4;
  constexpr size_t base=4+sizeof(name),outer=base+22,begin=outer+8;
  std::vector<std::byte> bytes(begin+extent+52);
  std::memcpy(bytes.data(),"LFXT",4);
  std::memcpy(bytes.data()+4,name,sizeof(name));
  Put32(bytes,base+1,width);Put32(bytes,base+5,height);
  Put32(bytes,base+13,1);Put32(bytes,base+17,extent);
  Put32(bytes,outer,extent+56);Put32(bytes,outer+4,extent+52);
  Trailer(bytes,6,width,height);
  const auto footer=begin+extent;
  Put32(bytes,footer+28,0x80800002);Put32(bytes,footer+48,0xa00);
  const auto hash=hulk::eor::ResourceHash(name);
  auto section=FindOriginalLfxtInlineSection(bytes,hash);assert(section);
  auto decode=[&] {return DecodeOriginalStandaloneMip(bytes,hash,*section);};
  const auto mip=decode();
  assert(mip && mip->first.absolute_source_offsets_proven && mip->second.layouts.size()==1);
  assert(mip->second.layouts[0].source_offset==begin && !mip->second.layouts[0].from_stream_archive);
  Put32(bytes,footer+44,1u<<6);assert(!decode());Put32(bytes,footer+44,0);
  Put32(bytes,footer+28,0x80400002);assert(!decode());Put32(bytes,footer+28,0x80800002);
  bytes[base+21]=std::byte{1};assert(!decode());bytes[base+21]=std::byte{};
  Put32(bytes,base+17,extent-4);assert(!decode());
}
void CheckPackedStandaloneBC() {
  constexpr char name[]="PackedAtlas";
  constexpr uint32_t width=16,height=16,extent=8192,levels=3;
  constexpr size_t base=4+sizeof(name),outer=base+18+4*levels,begin=outer+8;
  std::vector<std::byte> bytes(begin+extent+52);
  std::memcpy(bytes.data(),"LFXT",4);
  std::memcpy(bytes.data()+4,name,sizeof(name));
  Put32(bytes,base+1,width);Put32(bytes,base+5,height);
  Put32(bytes,base+9,std::bit_cast<uint32_t>(16.0f));
  Put32(bytes,base+13,levels);
  Put32(bytes,outer,extent+56);Put32(bytes,outer+4,extent+52);
  Trailer(bytes,0x12,width,height);
  const auto footer=begin+extent;
  Put32(bytes,footer+28,0x81000002u);
  Put32(bytes,footer+44,2u<<6);Put32(bytes,footer+48,0xa00u);
  // Independently mark each expected packed block so the CPU untile
  // path must return the correct mip data, not duplicate the base.
  constexpr uint32_t starts[]{4u,2u,1u};
  for(uint32_t i=0;i<levels;++i) {
    const auto side=4u>>i;
    for(uint32_t y=0;y<side;++y)for(uint32_t x=0;x<side;++x) {
      const auto offset=OriginalTiled2DOffset(starts[i]+x,y,32u,8u);
      for(uint32_t byte=0;byte<8u;++byte)
        bytes[begin+offset+byte]=std::byte(1u+i*32u+y*side+x);
    }
  }
  const auto hash=hulk::eor::ResourceHash(name);
  const auto section=FindOriginalLfxtInlineSection(bytes,hash);assert(section);
  auto decode=[&]{return DecodeOriginalStandaloneMip(bytes,hash,*section);};
  const auto packed=decode();assert(packed && packed->second.layouts.size()==levels);
  assert(packed->first.absolute_source_offsets_proven);
  auto image=PrepareExplicitOriginalMips(packed->second.format,packed->second.layouts,bytes,{});
  assert(image.mips.size()==levels);
  for(uint32_t i=0;i<levels;++i) {
    const auto& mip=image.mips[i];const auto side=4u>>i;
    assert(mip.width==(width>>i) && mip.height==(height>>i));
    assert(mip.blocks.size()==size_t(side)*side*8u);
    for(size_t j=0;j<mip.blocks.size();++j)
      assert(mip.blocks[j]==std::byte(1u+i*32u+uint32_t(j/8u)));
  }
  auto overlap=packed->second.layouts;
  overlap[1].source_x_blocks=4u;
  Reject([&]{ValidateOriginalMipPayloadRanges(bytes,{},*section,packed->first,packed->second.format,overlap);});
  Put32(bytes,footer+48,0x1a00u);assert(!decode());
  Put32(bytes,footer+48,0xa00u);
  Put32(bytes,base+13,4u);assert(!decode());
}
void CheckPackedStreamedBC3() {
  // Run 352 active dimensions and 4 December source catalog for
  // building_brick15a_ds: 512x256, 7 authored levels, 64x32 suffix.
  // Synthetic tagged blocks verify the recovered layout, not actual art.
  constexpr char name[]="building_brick15a_ds";
  constexpr uint32_t rw=64,rh=32,n=4,count=3,extent=32768;
  constexpr size_t base=4+sizeof(name),flag=base+17+4*n,
      outer=flag+10+8*count,begin=outer+8;
  constexpr uint32_t high_sizes[]{131072u,32768u,16384u};
  std::vector<std::byte> lfxt(begin+extent+52u);
  std::vector<std::byte> stream(4u+high_sizes[0]+high_sizes[1]+high_sizes[2]+52u);
  std::memcpy(lfxt.data(),"LFXT",4);std::memcpy(lfxt.data()+4,name,sizeof(name));
  const auto hash=hulk::eor::ResourceHash(name);
  const auto stream_hash=hulk::eor::ResourceHash("building_brick15a_ds_STREAM");
  assert(hash==0x7c34ccd9u);
  Put32(lfxt,base+1,rw);Put32(lfxt,base+5,rh);
  Put32(lfxt,base+9,std::bit_cast<uint32_t>(std::sqrt(float(rw*rh))));
  Put32(lfxt,base+13,n);
  lfxt[flag]=std::byte{1};Put32(lfxt,flag+1,stream_hash);
  lfxt[flag+9]=std::byte{count};
  OriginalLfxtStreamTable table{};
  table.original_count_offset=flag+9;table.original_entries_offset=flag+10;
  uint32_t cursor=4;
  for(uint32_t i=0;i<count;++i) {
    const uint32_t w=512u>>i,h=256u>>i;
    const float metric=std::sqrt(float(w*h));
    Put32(lfxt,flag+10+8*i,high_sizes[i]);
    Put32(lfxt,flag+14+8*i,std::bit_cast<uint32_t>(metric));
    table.levels.push_back({high_sizes[i],metric});
    table.summed_source_bytes+=high_sizes[i];
    std::fill_n(stream.begin()+cursor,high_sizes[i],std::byte(i+1u));
    cursor+=high_sizes[i];
  }
  Put32(lfxt,outer,extent+56);Put32(lfxt,outer+4,extent+52);
  Trailer(lfxt,0x14,rw,rh);
  const auto footer=begin+extent;
  Put32(lfxt,footer+28,0x810000feu);Put32(lfxt,footer+44,3u<<6);
  Put32(lfxt,footer+48,0x4a00u);
  Put32(stream,0,static_cast<uint32_t>(stream.size()-4u));
  Trailer(stream,0x14,512,256);
  const auto sf=stream.size()-52u;
  Put32(stream,sf+28,0x840000feu);Put32(stream,sf+44,2u<<6);
  Put32(stream,sf+48,0x20a00u);
  std::fill_n(lfxt.begin()+begin,16384u,std::byte{4});
  constexpr uint32_t ys[]{4u,2u,1u};
  for(uint32_t i=1;i<n;++i)
    for(uint32_t y=0;y<(rh>>i)/4u;++y)
      for(uint32_t x=0;x<(rw>>i)/4u;++x) {
        const auto at=begin+16384u+OriginalTiled2DOffset(x,ys[i-1]+y,32u,16u);
        for(uint32_t k=0;k<16u;++k)lfxt[at+k]=std::byte(4u+i);
      }
  const auto section=FindOriginalLfxtInlineSection(lfxt,hash);assert(section);
  OriginalStreamLink link{hash,stream_hash,
      {stream_hash,4u,static_cast<uint32_t>(stream.size()),0u},flag+1u};
  const auto parsed=ParseOriginalLfxtStreamTable(lfxt,link);
  assert(parsed && parsed->levels.size()==count);
  auto decode=[&]{return DecodeOriginalPackedStreamMips(lfxt,stream,hash,*section,link,table);};
  const auto old=ReconstructOriginalLfxtMipPlan(lfxt,hash,*section,table);
  assert(old && old->levels.size()==5u);
  const auto decoded=decode();assert(decoded && decoded->second.layouts.size()==7u);
  const auto& plan=decoded->first;const auto& gpu=decoded->second;
  assert(plan.absolute_source_offsets_proven && gpu.format==XenosTextureFormat::BC3);
  auto image=PrepareExplicitOriginalMips(gpu.format,gpu.layouts,lfxt,stream);
  assert(image.mips.size()==7u);
  for(uint32_t i=0;i<7u;++i) {
    const auto& mip=image.mips[i];
    assert(mip.width==(512u>>i) && mip.height==(256u>>i));
    assert(std::all_of(mip.blocks.begin(),mip.blocks.end(),
      [i](std::byte b){return b==std::byte(i+1u);}));
  }
  auto overlap=gpu.layouts;overlap[5].source_y_blocks=4u;
  Reject([&]{ValidateOriginalMipPayloadRanges(lfxt,stream,*section,plan,gpu.format,overlap);});
  auto gap=gpu.layouts;gap[1].source_offset+=16u;
  Reject([&]{ValidateOriginalMipPayloadRanges(lfxt,stream,*section,plan,gpu.format,gap);});
  Put32(stream,sf+48,0xa00u);assert(!decode());Put32(stream,sf+48,0x20a00u);
  Put32(lfxt,flag+5,1u);assert(!decode());Put32(lfxt,flag+5,0u);
  Put32(lfxt,footer+44,2u<<6);assert(!decode());
}
} // namespace
int main() {
  CheckPackedStreamedBC3();
  CheckStandalone();
  CheckPackedStandaloneBC();
  // GPU descriptor fixture coverage: DXT1 (0x12), DXT4_5 (0x14),
  // RGBA8 (0x06; synthetic regression), RGBA16_EXPAND (0x1d).
  // A synthetic format fixture is not evidence of a live Hulk Draw binding.
  Case(0x12,8,64,32,{{128,64,8192,true},{64,32,8192,false},
                       {32,16,8192,false}});
  Case(0x13,16,32,32,{{256,256,65536,true},
                         {128,128,16384,true},{64,64,16384,true},
                         {32,32,16384,false},{16,16,16384,false}});
  Case(0x14,16,32,32,{{256,256,65536,true},
                         {128,128,16384,true},{64,64,16384,true},
                         {32,32,16384,false},{16,16,16384,false}});
  Case(0x06,4,256,256,{{1024,1024,4194304,true},
                          {512,512,1048576,true},
                          {256,256,262144,false}});
  Case(0x1d,8,256,256,{{1024,1024,8388608,true},
                          {512,512,2097152,true},
                          {256,256,524288,false}});
}
