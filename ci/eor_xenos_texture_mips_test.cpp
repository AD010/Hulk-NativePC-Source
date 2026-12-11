#include "../native_port/src/eor_xenos_texture_mips.h"
#include "../native_port/src/eor_texture_format_info.h"
#include "../native_port/src/eor_runtime_pixel_image.h"
#include "../native_port/src/eor_usa_material_textures.h"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>
using namespace hulk::eor::textures;
namespace {
template<typename F> void Reject(F f) {
  bool failed=false;try{f();}catch(const std::invalid_argument&){failed=true;}
  assert(failed);
}
}
int main() {
  // Exhaust all feature-bit combinations before issuing any AVX2 instruction.
  // A missing OSXSAVE bit, disabled YMM state or an absent leaf 7 must
  // select the scalar path even when another feature bit is advertised.
  for(unsigned max=0;max<9;++max)
    for(unsigned flags=0;flags<8;++flags)
      for(unsigned xcr0=0;xcr0<8;++xcr0)
        for(unsigned avx2=0;avx2<2;++avx2)
          assert(hulk::eor::cpu::HasUsableAvx2(max,flags<<26,xcr0,avx2<<5)==
              (max>=7 && flags==7 && (xcr0&6)==6 && avx2));

  {
    // Differential test against the exact former full-image traversal.
    // Include R8 groups crossing a tile row, packed origins, partial
    // macro tiles, and all supported bytes-per-block.
    using namespace hulk::eor::xdk;
    uint32_t seed=0x81c7a521u;
    const auto next=[&](){seed=seed*1664525u+1013904223u;return seed;};
    for(uint32_t bpb:{1u,4u,8u,16u})for(unsigned i=0;i<2048;++i) {
      RuntimePixelLayout p{};
      p.block=1;p.bpb=bpb;p.pitch=32u*(1u+next()%9u);
      p.origin_x=next()%p.pitch;p.origin_y=next()%64u;
      p.width=1u+next()%(p.pitch-p.origin_x);p.height=1u+next()%97u;
      uint64_t expected=0;
      for(uint32_t y=0;y<p.height;++y)for(uint32_t x=0;x<p.width;++x)
        expected=std::max(expected,OriginalTiled2DOffset(
            x+p.origin_x,y+p.origin_y,p.pitch,p.bpb)+p.bpb);
      assert(RuntimePixelTiledEnd(p)==expected);
    }
    RuntimePixelDecodeCache cache;
    const std::array<uint32_t,6> row{0x08004802,0x0fdca086,0x000003ff,0x00280c14,3,0x200};
    std::vector<std::byte> raw(4096,std::byte{7});
    const auto read=[&](uint32_t address,std::byte* out,size_t size) {
      if(address!=0x0fdca000u || size!=raw.size())return false;
      std::copy(raw.begin(),raw.end(),out);return true;
    };
    const auto first=CaptureRuntimePixelImage(1u,row,read,raw.size(),&cache);
    assert(first && CaptureRuntimePixelImage(1u,row,read,raw.size(),&cache)==first);
    raw.back()=std::byte{19};
    const auto changed=CaptureRuntimePixelImage(1u,row,read,raw.size(),&cache);
    assert(changed && changed!=first && changed->pixels[4092]==std::byte{19});
    assert(first->pixels[4092]==std::byte{7});
    const auto other=CaptureRuntimePixelImage(2u,row,read,raw.size(),&cache);
    assert(other && other!=changed);
    const auto fail=[](uint32_t,std::byte*,size_t){return false;};
    assert(!CaptureRuntimePixelImage(2u,row,fail,raw.size(),&cache));
  }
  {
    // Exact scalar/dispatch comparison, including unaligned pointers, tails
    // and untouched bytes. On the portable compiler this tests the fallback.
    std::array<std::byte,1088> input{},expected{},output{};
    for(size_t i=0;i<input.size();++i)input[i]=std::byte((i*19+i/7)%256);
    const auto compare=[&]<unsigned Word>() {
      for(size_t a=0;a<16;++a)for(size_t b=0;b<16;++b)
        for(size_t n=0;n<=1024;n+=Word) {
          expected.fill(std::byte{0xdd});output=expected;
          SwapEndianScalar<Word>(expected.data()+a,input.data()+b,n);
          SwapEndianRow<Word>(output.data()+a,input.data()+b,n);
          assert(output==expected);
        }
    };
    compare.template operator()<2>();
    compare.template operator()<4>();
    for(size_t n=0;n<=1024;++n) {
      output.fill(std::byte{0xdd});
      hulk::eor::xdk::CopyRuntimeLinearRow<3>(input.data(),output.data()+1,n);
      for(size_t i=0;i<n;++i)assert(output[i+1]==input[i^3u]);
      assert(output[0]==std::byte{0xdd} && output[n+1]==std::byte{0xdd});
    }
    SourceMipLayout row;
    row.width=41;row.height=3;row.storage_pitch_blocks=64;row.storage_height_blocks=5;
    row.source_x_blocks=7;row.source_y_blocks=1;row.tiling=XenosTileMode::Linear;
    std::vector<std::byte> raw(64u*5u*4u);
    for(size_t i=0;i<raw.size();++i)raw[i]=std::byte((i*17u+i/9u)&255u);
    for(auto endian:{XenosDataEndian::NoSwap,XenosDataEndian::Swap16,XenosDataEndian::Swap32}) {
      row.endian=endian;
      const auto result=PrepareExplicitOriginalMips(XenosTextureFormat::RGBA8,
          std::span(&row,1),raw,{});
      const unsigned lane=endian==XenosDataEndian::NoSwap?0u:endian==XenosDataEndian::Swap16?1u:3u;
      for(size_t y=0;y<3;++y)for(size_t i=0;i<41u*4u;++i)
        assert(result.mips[0].blocks[y*41u*4u+i]==raw[((y+1u)*64u+7u)*4u+(i^lane)]);
    }
  }
  {
    using hulk::eor::xdk::IsOriginalRuntime1DRow;
    constexpr std::array<uint32_t,6> row{0x08004802,0x0fdca086,0x000003ff,0x00280c14,3,0x200};
    static_assert(IsOriginalRuntime1DRow(row));
    // Run350's recorded fetch descriptor; generated fixture pixels exercise
    // the real capture/byte-lane path, not a dump of the original LUT art.
    std::array<std::byte,4096> source{};
    for(size_t i=0;i<source.size();++i)source[i]=std::byte((i*13u+i/4u)&255u);
    size_t reads=0;
    const auto captured=hulk::eor::xdk::CaptureRuntimePixelImage(0xefdca000u,row,
        [&](uint32_t address,std::byte* data,size_t bytes) {
          ++reads;
          if(address!=0x0fdca000u || bytes!=source.size())return false;
          std::copy(source.begin(),source.end(),data);return true;
        },source.size());
    assert(captured && reads==1u && captured->width==1024u && captured->height==1u &&
        captured->row_pitch==4096u &&
        hulk::eor::xdk::MatchesRuntimePixelImage(*captured,0xefdca000u,row));
    for(size_t i=0;i<source.size();++i)assert(captured->pixels[i]==source[i^3u]);
    assert(!hulk::eor::xdk::MatchesRuntimePixelImage(*captured,0xefdca004u,row));
    for(unsigned w=1;w<=4096;++w) {
      auto f=row;f[2]=w-1;f[0]=(f[0]&~(511u<<22))|(((w+31)/32)<<22);
      assert(IsOriginalRuntime1DRow(f));f[2]|=8192;assert(!IsOriginalRuntime1DRow(f));
    }
    for(unsigned fmt=0;fmt<64;++fmt) {
      auto f=row;f[1]=(f[1]&~63u)|fmt;assert(IsOriginalRuntime1DRow(f)==(fmt==6));
    }
    for(unsigned bit:{0u,2u,31u}){auto f=row;f[0]^=1u<<bit;assert(!IsOriginalRuntime1DRow(f));}
    for(unsigned bit:{10u,11u,12u}){auto f=row;f[5]^=1u<<bit;assert(!IsOriginalRuntime1DRow(f));}
    for(unsigned bit:{2u,6u,9u}){auto f=row;f[4]^=1u<<bit;assert(!IsOriginalRuntime1DRow(f));}
  }
  {
    hulk::eor::xdk::RuntimePixelReadBudget reads(16,3);
    reads.Begin(1);
    assert(!reads.Charge(0));
    assert(reads.Charge(4));
    assert(reads.Charge(4));
    assert(!reads.Charge(9));
    assert(reads.Remaining()==8);
    assert(reads.Charge(4));
    assert(!reads.Charge(1));
    reads.Begin(1);
    assert(!reads.Charge(1));
    reads.Begin(2);
    assert(reads.Charge(16));
    assert(!reads.Charge(1));
    assert(reads.Remaining()==0);
  }
  using F=XenosTextureFormat;
  using S=OriginalLfxtStorageFamily;
  static_assert(GetTextureBlockInfo(F::BC1).bytes_per_block==8);
  static_assert(GetTextureBlockInfo(F::BC4).family==S::BC_8ByteBlock);
  static_assert(GetTextureBlockInfo(F::BC2).pixels_per_block==4);
  static_assert(GetTextureBlockInfo(F::BC3).bytes_per_block==16);
  static_assert(GetTextureBlockInfo(F::BC5).family==S::BC_16ByteBlock);
  static_assert(GetTextureBlockInfo(F::RGBA8).pixels_per_block==1);
  static_assert(GetTextureBlockInfo(F::RGBA16F).bytes_per_block==8);
  static_assert(GetTextureBlockInfo(F::R8).bytes_per_block==1);
  Reject([]{(void)GetTextureBlockInfo(static_cast<F>(255));});
  assert(OriginalTiled2DOffset(0,0,64,8)==0);
  assert(OriginalTiled2DOffset(1,0,64,8)==8);
  assert(OriginalTiled2DOffset(0,1,64,8)==16);
  assert(OriginalTiled2DOffset(0,2,64,8)==512);
  assert(OriginalTiled2DOffset(32,0,64,8)==8192);
  assert(OriginalTiled2DOffset(0,32,64,8)==16384);
  assert(OriginalTiled2DOffset(1,0,64,16)==32);
  assert(OriginalTiled2DOffset(0,2,64,16)==1024);
  Reject([]{(void)OriginalTiled2DOffset(0,0,31,8);});
  // A padded 32x32 Xenos DXT1 block page with 16x16 sampled blocks.
  std::vector<std::byte> tiled(32u*32u*8u);
  for(uint32_t y=0;y<16;++y)for(uint32_t x=0;x<16;++x) {
    auto p=OriginalTiled2DOffset(x,y,32,8);
    for(uint32_t b=0;b<8;++b)
      tiled[static_cast<size_t>(p+b)]=std::byte((x+y*16+b)&255);
  }
  SourceMipLayout level;
  level.width=64;level.height=64;
  level.storage_pitch_blocks=level.storage_height_blocks=32;
  level.tiling=XenosTileMode::Tiled2D;level.endian=XenosDataEndian::NoSwap;
  auto result=PrepareExplicitOriginalMips(XenosTextureFormat::BC1,
       std::span(&level,1),tiled,{});
  assert(result.mips.size()==1 && result.mips[0].row_pitch_bytes==128 &&
         result.mips[0].blocks.size()==2048);
  for(uint32_t y=0;y<16;++y)for(uint32_t x=0;x<16;++x)
    for(uint32_t b=0;b<8;++b)
      assert(result.mips[0].blocks[(y*16+x)*8+b]==std::byte((x+y*16+b)&255));
  // Explicit packed tail source origin: only a single BC3 block at offset
  // (5,7) inside a shared 32x32 tiled page. Guest endian mode is mandatory.
  std::vector<std::byte> packed(32u*32u*16u);
  auto pos=OriginalTiled2DOffset(5,7,32,16);
  for(uint32_t i=0;i<16;++i)packed[static_cast<size_t>(pos+i)]=std::byte(i);
  SourceMipLayout tail;
  tail.from_stream_archive=true;tail.width=4;tail.height=4;
  tail.storage_pitch_blocks=32;tail.storage_height_blocks=32;
  tail.source_x_blocks=5;tail.source_y_blocks=7;
  tail.tiling=XenosTileMode::Tiled2D;tail.endian=XenosDataEndian::Swap16;
  auto bc3=PrepareExplicitOriginalMips(XenosTextureFormat::BC3,
      std::span(&tail,1),{},packed);
  for(uint32_t i=0;i<16;++i)
    assert(bc3.mips[0].blocks[i]==std::byte(i^1));
  tail.endian=XenosDataEndian::Unknown;
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC3,
      std::span(&tail,1),{},packed);});
  tail.endian=XenosDataEndian::Swap16;tail.source_x_blocks=33;
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC3,
      std::span(&tail,1),{},packed);});
  tail.source_x_blocks=5;
  tail.tiling=static_cast<XenosTileMode>(255);
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC3,
      std::span(&tail,1),{},packed);});
  tail.tiling=XenosTileMode::Tiled2D;
  tail.endian=static_cast<XenosDataEndian>(255);
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC3,
      std::span(&tail,1),{},packed);});
  // Literal consecutive BC1 8x8, 4x4 levels with no invented lower mip.
  std::vector<std::byte> linear(40);
  for(uint32_t i=0;i<linear.size();++i)linear[i]=std::byte(i);
  SourceMipLayout m0;
  m0.width=8;m0.height=8;m0.storage_pitch_blocks=2;
  m0.storage_height_blocks=2;m0.tiling=XenosTileMode::Linear;
  m0.endian=XenosDataEndian::NoSwap;
  SourceMipLayout m1=m0;
  m1.width=4;m1.height=4;m1.source_offset=32;
  // Each 4x4 BC1 mip is one 8-byte source block. A copied 2x2
  // storage extent from mip0 would incorrectly claim 32 bytes and
  // borrow data from the following ARC record.
  m1.storage_pitch_blocks=1;
  m1.storage_height_blocks=1;
  auto chain=PrepareExplicitOriginalMips(XenosTextureFormat::BC1,
      std::vector<SourceMipLayout>{m0,m1},linear,{});
  assert(chain.mips.size()==2 && chain.mips[0].blocks.size()==32 &&
         chain.mips[1].blocks.size()==8 && chain.mips[1].blocks[0]==std::byte(32));
  std::vector<SourceMipLayout> invented(5,m1);
  invented[0]=m0;
  for(size_t k=1;k<invented.size();++k) {
    invented[k].width=1;
    invented[k].height=1;
  }
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC1,
      invented,linear,{});});
  m1.width=2;
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC1,
      std::vector<SourceMipLayout>{m0,m1},linear,{});});
  m1.width=4;m1.source_offset=39;
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC1,
      std::vector<SourceMipLayout>{m0,m1},linear,{});});
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::Unknown,
      std::vector<SourceMipLayout>{m0},linear,{});});
  // BC4/BC5 are physically the same 8/16-byte Xenos tiled block families
  // as BC1/BC3, but retain their different GPU channel semantics.
  tail.source_x_blocks=5;
  tail.endian=XenosDataEndian::NoSwap;
  auto bc5=PrepareExplicitOriginalMips(XenosTextureFormat::BC5,
      std::span(&tail,1),{},packed);
  assert(bc5.mips.size()==1 && bc5.mips[0].blocks.size()==16);
  auto bc4=PrepareExplicitOriginalMips(XenosTextureFormat::BC4,
      std::span(&tail,1),{},packed);
  assert(bc4.mips.size()==1 && bc4.mips[0].blocks.size()==8);
  // Actual 8-byte-per-texel source family for original 16-bit HDR lightmaps.
  SourceMipLayout float_mip;
  float_mip.width=8;float_mip.height=8;
  float_mip.storage_pitch_blocks=8;float_mip.storage_height_blocks=8;
  float_mip.tiling=XenosTileMode::Linear;
  float_mip.endian=XenosDataEndian::NoSwap;
  std::vector<std::byte> rgbaf(8u*8u*8u);
  auto hdr=PrepareExplicitOriginalMips(XenosTextureFormat::RGBA16F,
      std::span(&float_mip,1),rgbaf,{});
  assert(hdr.mips.size()==1 && hdr.mips[0].row_pitch_bytes==64 &&
         hdr.mips[0].blocks.size()==512);
  // A resource must not borrow storage from the following mip or a trailer.
  // Prior implementation only checked the entire ARC byte span, allowing
  // an 8x8 footprint to read from a shorter 8-byte current allocation.
  std::vector<std::byte> short_level(64u, std::byte{0x7f});
  std::vector<std::byte> trailing_record(64u, std::byte{0x33});
  short_level.insert(short_level.end(), trailing_record.begin(),
                     trailing_record.end());
  SourceMipLayout too_large=m0;
  too_large.width=8; too_large.height=8;
  too_large.storage_pitch_blocks=4; too_large.storage_height_blocks=4;
  // Entire source still contains only 128 bytes (vs required 128 for the
  // declared level), so now test a missing-offset case independently.
  too_large.source_offset=8;
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::BC1,
      std::span(&too_large,1),short_level,{});});
  // The same check must apply to uncompressed RGBA8 source pixels.
  SourceMipLayout rgba_level;
  rgba_level.width=8; rgba_level.height=8;
  rgba_level.storage_pitch_blocks=8;rgba_level.storage_height_blocks=8;
  rgba_level.tiling=XenosTileMode::Linear;
  rgba_level.endian=XenosDataEndian::NoSwap;
  std::vector<std::byte> rgba_truncated(8u*8u*4u-1u, std::byte{0x11});
  Reject([&]{(void)PrepareExplicitOriginalMips(XenosTextureFormat::RGBA8,
      std::span(&rgba_level,1),rgba_truncated,{});});
  // Runtime frontend texture without an ARC identity: preserve source pitch,
  // endian lanes and the actual owner, without reading trailing row padding.
  using namespace hulk::eor::xdk;
  std::array<uint32_t,6> fetch{2u|(1u<<22),6u|(2u<<6)|(1u<<12),
      1u|(1u<<13),0xc14u,0u,1u<<9};
  std::vector<std::byte> pixels(136);
  for(size_t k=0;k<pixels.size();++k)pixels[k]=std::byte(k&255u);
  const auto read=[&](uint32_t address,std::byte* dst,size_t n) {
    if(address!=4096u || n!=pixels.size())return false;
    std::copy_n(pixels.data(),n,dst);return true;
  };
  auto image=CaptureRuntimePixelImage(42u,fetch,read,1024);
  assert(image && image->width==2 && image->height==2 && image->row_pitch==8);
  assert(MatchesRuntimePixelImage(*image,42u,fetch));
  assert(!MatchesRuntimePixelImage(*image,43u,fetch));
  for(size_t k=0;k<16;++k) {
    const auto source=k<8?k:128+k-8;
    assert(image->pixels[k]==pixels[source^3u]);
  }
  assert(!CaptureRuntimePixelImage(42u,fetch,read,100));
  fetch[3]=0xd10u; // identity RGBA swizzle, as used by native UI textures
  const auto rgba=CaptureRuntimePixelImage(42u,fetch,read,1024);
  assert(rgba && MatchesRuntimePixelImage(*rgba,42u,fetch) && rgba->pixels==image->pixels);
  fetch[3]=0xc14u;
  assert(!MatchesRuntimePixelImage(*rgba,42u,fetch));
  RuntimePixelFrameCache cache(32u);
  cache.Begin(1);
  auto first=cache.Adopt(image);
  assert(first && cache.ChargedBytes()==16);
  auto identical=CaptureRuntimePixelImage(42u,fetch,read,1024);
  assert(identical && identical!=first);
  assert(cache.Adopt(identical)==first && cache.ChargedBytes()==16);
  auto changed=std::make_shared<RuntimePixelImage>(*image);
  changed->pixels[0]^=std::byte{1};
  auto second=cache.Adopt(changed);
  assert(second && second!=first && cache.ChargedBytes()==32);
  assert(first->pixels[0]!=second->pixels[0]);
  assert(cache.Adopt(std::make_shared<RuntimePixelImage>(*changed))==second);
  assert(!cache.Adopt(image)); // earlier version would consume a new generation
  cache.Begin(2);
  assert(cache.ChargedBytes()==0 && cache.Adopt(image)==image);
  assert(cache.ChargedBytes()==16 && second->pixels[0]!=image->pixels[0]);
  fetch[5]|=1u<<11;
  const auto packed_base=DecodeRuntimePixelLayout(fetch);
  assert(packed_base && packed_base->origin_x==16u && packed_base->origin_y==0u);
  std::vector<std::byte> packed_linear(200);
  for(size_t k=0;k<packed_linear.size();++k)packed_linear[k]=std::byte(k&255u);
  const auto small=CaptureRuntimePixelImage(42u,fetch,
      [&](uint32_t address,std::byte* dst,size_t n) {
        if(address!=4096u || n!=packed_linear.size())return false;
        std::copy_n(packed_linear.data(),n,dst);return true;
      },1024);
  assert(small && small->pixels.size()==16);
  for(size_t k=0;k<16;++k) {
    const size_t from=k<8?64+k:192+k-8;
    assert(small->pixels[k]==packed_linear[from^3u]);
  }
  // Wide compressed packed base starts at y=16 texels (four BC blocks).
  // 128 texels of pitch = 32 BC blocks (fetch pitch field = 4).
  const std::array<uint32_t,6> small_bc{0x81000002u,0x1012u,
      63u|(7u<<13),0xd10u,0u,0xa00u};
  const auto small_layout=DecodeRuntimePixelLayout(small_bc);
  assert(small_layout && small_layout->origin_x==0u && small_layout->origin_y==4u &&
         small_layout->pitch==32u);
  std::vector<std::byte> small_tiles(32u*32u*8u);
  for(uint32_t y=0;y<2u;++y)for(uint32_t x=0;x<16u;++x) {
    const auto from=OriginalTiled2DOffset(x,y+4u,32u,8u);
    for(uint32_t b=0;b<8u;++b)small_tiles[static_cast<size_t>(from)+b]=std::byte(x+y*16u+b);
  }
  const auto small_bc_image=CaptureRuntimePixelImage(43u,small_bc,
      [&](uint32_t address,std::byte* dst,size_t n) {
        if(address!=4096u || n>small_tiles.size())return false;
        std::copy_n(small_tiles.data(),n,dst);return true;
      },16u<<20);
  assert(small_bc_image && small_bc_image->pixels.size()==256u);
  for(uint32_t y=0;y<2u;++y)for(uint32_t x=0;x<16u;++x)
    for(uint32_t b=0;b<8u;++b)
      assert(small_bc_image->pixels[(y*16u+x)*8u+b]==std::byte(x+y*16u+b));
  // Actual #254 descriptor shape, flags and sampling controls; the
  // physical address is relocated to a synthetic fixture allocation.
  const std::array<uint32_t,6> frontend{0x880048feu,0x1012u,
      0x59e3bfu,0xa80d10u,3u,0xa00u};
  const auto layout=DecodeRuntimePixelLayout(frontend);
  assert(layout && layout->width==960u && layout->height==720u &&
         layout->format==18u && layout->pitch==256u &&
         layout->bpb==8u && layout->block==4u && layout->tiled);
  std::vector<std::byte> frontend_storage(256u*192u*8u);
  for(uint32_t y=0;y<180u;++y)for(uint32_t x=0;x<240u;++x) {
    const auto address=OriginalTiled2DOffset(x,y,256u,8u);
    for(uint32_t b=0;b<8u;++b)
      frontend_storage[static_cast<size_t>(address)+b]=std::byte((x+3u*y+b)&255u);
  }
  const auto frontend_image=CaptureRuntimePixelImage(42u,frontend,
      [&](uint32_t address,std::byte* data,size_t count) {
        if(address!=4096u || count>frontend_storage.size())return false;
        std::copy_n(frontend_storage.data(),count,data);return true;
      },16u<<20);
  assert(frontend_image && frontend_image->row_pitch==1920u &&
         frontend_image->pixels.size()==345600u &&
         MatchesRuntimePixelImage(*frontend_image,42u,frontend));
  for(uint32_t y=0;y<180u;++y)for(uint32_t x=0;x<240u;++x)
    for(uint32_t b=0;b<8u;++b)
      assert(frontend_image->pixels[(y*240u+x)*8u+b]==std::byte((x+3u*y+b)&255u));

  // Exact #256 descriptor (physical base relocated for the fixture):
  // 1280x720 linear BGRA with 8-in-32 endian and B,G,R,ONE swizzle.
  const std::array<uint32_t,6> movie{0x0a004802u,0x1086u,
      0x59e4ffu,0x281414u,3u,0x200u};
  const auto movie_layout=DecodeRuntimePixelLayout(movie);
  assert(movie_layout && movie_layout->width==1280u && movie_layout->height==720u &&
         movie_layout->pitch==1280u && !movie_layout->tiled &&
         movie_layout->endian_xor==3u);
  std::vector<std::byte> movie_bytes(1280u*720u*4u);
  for(size_t i=0;i<movie_bytes.size();i+=4) {
    movie_bytes[i]=std::byte{0x12};movie_bytes[i+1]=std::byte{0x34};
    movie_bytes[i+2]=std::byte{0x56};movie_bytes[i+3]=std::byte{0x78};
  }
  const auto movie_image=CaptureRuntimePixelImage(44u,movie,
      [&](uint32_t address,std::byte* dst,size_t n) {
        if(address!=4096u || n!=movie_bytes.size())return false;
        std::copy_n(movie_bytes.data(),n,dst);return true;
      },16u<<20);
  assert(movie_image && RuntimePixelOpaqueAlpha(*movie_image));
  const auto opaque=PrepareRuntimeOpaqueAlpha(*movie_image);
  assert(opaque.size()==movie_bytes.size() && movie_image->pixels[3]==std::byte{0x12});
  for(size_t i=0;i<opaque.size();i+=4) {
    assert(opaque[i]==std::byte{0x78} && opaque[i+1]==std::byte{0x56} &&
           opaque[i+2]==std::byte{0x34} && opaque[i+3]==std::byte{255});
  }
  // Check all four original endian modes on padded linear R8 rows,
  // including partial words and packed base origins. The oracle is the
  // original byte-by-byte guest address mapping, not the new fast path.
  for(uint32_t mode=0;mode<4u;++mode)
    for(uint32_t width: {1u,3u,5u,17u,33u})
      for(bool packed_origin: {false,true}) {
        const std::array<uint32_t,6> odd{2u|(2u<<22),
            2u|(mode<<6)|(1u<<12),(width-1u)|(2u<<13),
            0xd10u,0u,(1u<<9)|(packed_origin?(1u<<11):0u)};
        const auto p=DecodeRuntimePixelLayout(odd);
        assert(p && p->width==width && p->height==3u && p->bpb==1u && !p->tiled);
        const auto start=size_t(p->origin_y)*p->pitch+p->origin_x;
        size_t bytes=start+2u*p->pitch+width;
        if(p->endian_xor)bytes=(bytes+3u)&~size_t(3u);
        std::vector<std::byte> raw(bytes);
        for(size_t i=0;i<raw.size();++i)
          raw[i]=std::byte((i*37u+i/7u)&255u);
        const auto actual=CaptureRuntimePixelImage(45u,odd,
            [&](uint32_t address,std::byte* dst,size_t count) {
              if(address!=4096u || count!=raw.size())return false;
              std::copy_n(raw.data(),count,dst);return true;
            },16u<<20);
        assert(actual && actual->row_pitch==width && actual->pixels.size()==3u*width);
        for(size_t y=0;y<3u;++y)for(size_t x=0;x<width;++x)
          assert(actual->pixels[y*width+x]==raw[(start+y*p->pitch+x)^p->endian_xor]);
      }
  auto incompatible=movie;
  incompatible[3]=0x281014u; // B,G,R,ZERO is not the ONE contract
  assert(!DecodeRuntimePixelLayout(incompatible));

  // A real 128x128 BC3 XDK descriptor with six non-packed LODs. Base and
  // mip storage are separate 4-KiB-addressed allocations; each lower tiled
  // level has its own padded 32x32-block footprint, including the last LOD.
  {
    const std::array<uint32_t,6> mip_fetch{
        0x810000feu, 0x00001014u, 0x000fe07fu, 0x00a80d10u,
        5u<<6, (1u<<9)|(0x20u<<12)};
    const auto layout=DecodeRuntimePixelLayout(mip_fetch);
    assert(layout && layout->width==128u && layout->height==128u &&
        layout->format==20u && layout->mip_max_level==5u &&
        layout->address==0x1000u && layout->mip_address==0x20000u &&
        layout->tiled && !layout->packed_mips);
    std::vector<std::byte> base_storage(32u*32u*16u);
    std::vector<std::byte> mip_storage(5u*32u*32u*16u);
    for(size_t i=0;i<base_storage.size();++i)base_storage[i]=std::byte((i*3u+7u)&255u);
    for(size_t i=0;i<mip_storage.size();++i)mip_storage[i]=std::byte((i*5u+11u)&255u);
    const auto captured=CaptureRuntimePixelImage(0xe9945000u,mip_fetch,
        [&](uint32_t address,std::byte* out,size_t count) {
          const std::vector<std::byte>* source=nullptr;
          if(address==0x1000u)source=&base_storage;
          else if(address==0x20000u)source=&mip_storage;
          else return false;
          if(count>source->size())return false;
          std::copy_n(source->data(),count,out);return true;
        },16u<<20);
    assert(captured && captured->lower_mips.size()==5u);
    assert(captured->pixels.size()==128u*128u/16u*16u);
    const uint32_t dims[]{64u,32u,16u,8u,4u};
    const size_t sizes[]{4096u,1024u,256u,64u,16u};
    for(size_t i=0;i<5u;++i) {
      assert(captured->lower_mips[i].width==dims[i] &&
          captured->lower_mips[i].height==dims[i] &&
          captured->lower_mips[i].pixels.size()==sizes[i]);
      assert(captured->lower_mips[i].pixels[0]==mip_storage[i*32u*32u*16u]);
    }
    assert(captured->lower_mips.back().pixels[0]==mip_storage[4u*32u*32u*16u]);
    assert(MatchesRuntimePixelImage(*captured,0xe9945000u,mip_fetch));
    assert(!MatchesRuntimePixelImage(*captured,0xe9945004u,mip_fetch));
    auto broken=mip_fetch;broken[4]|=1u<<2; // non-zero MIP_MIN_LEVEL
    assert(!CaptureRuntimePixelImage(0xe9945000u,broken,
        [&](uint32_t,std::byte*,size_t){return false;},16u<<20));
    auto no_mips=mip_fetch;no_mips[5]&=0x00000fffu; // no mip address
    const auto base_only=CaptureRuntimePixelImage(0xe9945000u,no_mips,
        [&](uint32_t address,std::byte* out,size_t count) {
          if(address!=0x1000u || count>base_storage.size())return false;
          std::copy_n(base_storage.data(),count,out);return true;
        },16u<<20);
    assert(base_only && base_only->lower_mips.empty());
  }

  // USA null-asset material entries keep the parameter+4 raw wrapper
  // separate from archive hashes. It is usable only when wrapper+24 is the
  // same live XDK object selected by the current pixel sampler slot.
  {
    struct GuestFixture { uint32_t base=0x00100000u; std::vector<std::byte> bytes=std::vector<std::byte>(0x2000); };
    const auto put=[&](GuestFixture& g,uint32_t address,uint32_t value) {
      const size_t at=address-g.base;
      assert(at+4u<=g.bytes.size());
      g.bytes[at]=std::byte(value>>24);g.bytes[at+1]=std::byte(value>>16);
      g.bytes[at+2]=std::byte(value>>8);g.bytes[at+3]=std::byte(value);
    };
    const auto read=[](void* opaque,uint32_t address,std::byte* out,size_t count) noexcept {
      auto& g=*static_cast<GuestFixture*>(opaque);
      if(address<g.base || uint64_t(address-g.base)+count>g.bytes.size())return false;
      std::copy_n(g.bytes.data()+(address-g.base),count,out);return true;
    };
    GuestFixture g;
    const uint32_t material=g.base+0x100u,selector=g.base+0x200u;
    const uint32_t parameters=g.base+0x300u,row=g.base+0x400u;
    const uint32_t groups=g.base+0x500u,wrapper=g.base+0x600u;
    const uint32_t texture=g.base+0x700u;
    put(g,selector,0u);
    put(g,material+160u,groups);put(g,material+164u,1u);
    put(g,material+184u,row);put(g,material+188u,1u);
    put(g,material+232u,1u);
    put(g,row,0u);
    g.bytes[row-g.base+8u]=std::byte{0};
    g.bytes[row-g.base+9u]=std::byte{1};
    put(g,groups,0x00000200u); // slot 0, count 1, parameter record 0
    put(g,parameters,0u);put(g,parameters+4u,wrapper);
    put(g,wrapper+24u,texture);
    const auto selected=native::ReadEnginePixelTextureParameters(
        material,selector,parameters,
        [&](uint32_t address,std::byte* out,size_t count) {
          return read(&g,address,out,count);
        });
    assert(selected && selected->asset[0]==0u &&
        selected->raw_wrapper[0]==wrapper && (selected->written&1u));
    std::array<uint32_t,16> bound{};bound[0]=texture;
    xdk::OriginalTextureOwners owners{};
    xdk::OriginalRawTextureWrappers raw{};
    const auto keys=xdk::ReadUsaMaterialPixelTextures(
        material,selector,parameters,bound,read,&g,&owners,&raw);
    assert(keys[0]==0u && owners[0].asset==0u && raw[0]==wrapper);
    bound[0]=texture+4u;
    const auto mismatch=xdk::ReadUsaMaterialPixelTextures(
        material,selector,parameters,bound,read,&g,&owners,&raw);
    assert(mismatch[0]==0u && raw[0]==0u);
    bound[0]=texture;
    assert(!xdk::MatchesOriginalRawTextureWrapper(
        wrapper,texture+4u,read,&g));
  }

}
