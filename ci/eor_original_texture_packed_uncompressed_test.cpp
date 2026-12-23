#include "eor_archive.h"
#include "eor_original_texture_gpu_layout.h"
#include "eor_original_texture_mip_ranges.h"
#include "eor_xenos_texture_mips.h"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace hulk::eor;
using namespace hulk::eor::textures;
static void BE32(std::vector<std::byte>& b,size_t p,uint32_t v) {
  for(unsigned i=0;i<4;++i)b[p+i]=std::byte((v>>(24u-8u*i))&255u);
}
static void PutName(std::vector<std::byte>& b,size_t p,const std::string& s) {
  for(size_t i=0;i<s.size();++i)b[p+i]=std::byte(static_cast<unsigned char>(s[i]));
}
static void Verify(XenosTextureFormat format) {
  const bool half=format==XenosTextureFormat::RGBA16F;
  const uint32_t bpb=half?8u:4u,storage=32u*32u*bpb,format_id=half?0x1du:0x06u;
  const std::string name=half?"central_park_zone_07_03_lightmap_dir":"central_park_zone_07_03_lightmap";
  const uint32_t hash=ResourceHash(name);
  const size_t base=5u+name.size(),outer=base+22u,data=outer+8u,desc=data+storage;
  std::vector<std::byte> b(desc+52u,std::byte{0});
  b[0]=std::byte{'L'};b[1]=std::byte{'F'};b[2]=std::byte{'X'};b[3]=std::byte{'T'};
  PutName(b,4,name);BE32(b,base+1u,8u);BE32(b,base+5u,8u);
  BE32(b,base+9u,std::bit_cast<uint32_t>(8.0f));BE32(b,base+13u,2u);
  BE32(b,base+17u,storage);b[base+21u]=std::byte{0xff};
  BE32(b,outer,static_cast<uint32_t>(b.size()-outer-4u));
  BE32(b,outer+4u,static_cast<uint32_t>(b.size()-outer-8u));
  for(uint32_t i=0;i<storage;++i)b[data+i]=std::byte((i*37u+11u)&255u);
  const std::array<uint32_t,13> words{3u,1u,0u,0u,0u,0xffff0000u,0xffff0000u,
    half?0x80400156u:0x80400002u,format_id,0xe007u,half?0xd11u:0xc14u,0x40u,0xa00u};
  for(size_t i=0;i<words.size();++i)BE32(b,b.size()-52u+4u*i,words[i]);
  const auto section=FindOriginalLfxtInlineSection(b,hash);
  if(!section)throw std::runtime_error("fixture section not found");
  const auto decoded=DecodeOriginalStandaloneMip(b,hash,*section);
  if(!decoded || decoded->first.levels.size()!=2 || decoded->second.layouts.size()!=2 ||
     decoded->second.layouts[0].source_x_blocks!=16u ||
     decoded->second.layouts[1].source_x_blocks!=8u ||
     decoded->second.layouts[0].source_offset!=data ||
     decoded->second.layouts[1].source_offset!=data)
    throw std::runtime_error("Xenos packed-tail layout mismatch");
  const auto prepared=PrepareExplicitOriginalMips(format,decoded->second.layouts,b,{});
  if(prepared.mips.size()!=2 || prepared.mips[0].width!=8 || prepared.mips[0].height!=8 ||
     prepared.mips[1].width!=4 || prepared.mips[1].height!=4 ||
     prepared.mips[0].blocks.size()!=64u*bpb || prepared.mips[1].blocks.size()!=16u*bpb ||
     OriginalTiled2DOffset(16u,0u,32u,bpb)!=128u ||
     OriginalTiled2DOffset(8u,0u,32u,bpb)!=64u)
    throw std::runtime_error("Xenos mip source addresses mismatch");
  auto overlap=decoded->second.layouts;overlap[1].source_x_blocks=16u;
  bool rejected=false;
  try{ValidateOriginalMipPayloadRanges(b,{},*section,decoded->first,format,overlap);}
  catch(const std::invalid_argument&){rejected=true;}
  if(!rejected)throw std::runtime_error("overlapping mip blocks accepted");
  auto endian=b;endian[endian.size()-52u+32u]|=std::byte{0x40};
  if(DecodeOriginalStandaloneMip(endian,hash,*section))
    throw std::runtime_error("invalid endian accepted");
}
int main() {
  try {Verify(XenosTextureFormat::RGBA8);Verify(XenosTextureFormat::RGBA16F);}
  catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
  std::cout<<"Original USA 8x8 RGBA8/RGBA16F packed lightmap regressions passed\n";
  return 0;
}