#include "../native_port/src/eor_native_pc_texture_package.h"
#include "../native_port/src/eor_original_texture_assets.h"
#include "../native_port/src/eor_original_texture_gpu_layout.h"
#include "../native_port/src/eor_original_texture_mip_ranges.h"
#include "../native_port/src/eor_xenos_texture_mips.h"

#include <array>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

using namespace hulk::eor;
using namespace hulk::eor::textures;

namespace {
void BE32(std::vector<std::byte>& bytes,size_t at,uint32_t value) {
  for(unsigned i=0;i<4;++i)
    bytes.at(at+i)=std::byte((value>>(24u-8u*i))&255u);
}
void PutName(std::vector<std::byte>& bytes,size_t at,const std::string& name) {
  for(size_t i=0;i<name.size();++i)
    bytes.at(at+i)=std::byte(static_cast<unsigned char>(name[i]));
}
}
int main() {
  constexpr uint32_t width=8,height=8;
  const std::string name="central_park_zone_07_03_lightmap";
  const uint32_t hash=ResourceHash(name),storage=32u*32u*4u;
  const size_t base=5u+name.size(),outer=base+22u,data=outer+8u,descriptor=data+storage;
  std::vector<std::byte> lfxt(descriptor+52u,std::byte{0});
  lfxt[0]=std::byte{'L'};lfxt[1]=std::byte{'F'};lfxt[2]=std::byte{'X'};lfxt[3]=std::byte{'T'};
  PutName(lfxt,4,name);
  BE32(lfxt,base+1u,width);BE32(lfxt,base+5u,height);
  BE32(lfxt,base+9u,std::bit_cast<uint32_t>(8.0f));
  BE32(lfxt,base+13u,2u);BE32(lfxt,base+17u,storage);
  lfxt[base+21u]=std::byte{0xff};
  BE32(lfxt,outer,static_cast<uint32_t>(lfxt.size()-outer-4u));
  BE32(lfxt,outer+4u,static_cast<uint32_t>(lfxt.size()-outer-8u));
  for(uint32_t i=0;i<storage;++i)lfxt[data+i]=std::byte((i*37u+11u)&255u);
  const std::array<uint32_t,13> words{
      3u,1u,0u,0u,0u,0xffff0000u,0xffff0000u,
      0x80400002u,0x06u,0xe007u,0xc14u,0x40u,0xa00u};
  for(size_t i=0;i<words.size();++i)BE32(lfxt,lfxt.size()-52u+4u*i,words[i]);

  const auto section=FindOriginalLfxtInlineSection(lfxt,hash);
  assert(section);
  const auto decoded=DecodeOriginalStandaloneMip(lfxt,hash,*section);
  assert(decoded && decoded->first.absolute_source_offsets_proven &&
         decoded->second.format==XenosTextureFormat::RGBA8 &&
         decoded->second.layouts.size()==2u);

  OriginalTexture source;
  source.hash=hash;source.original_bytes=lfxt;
  source.pinned_usa_index=true;
  source.original_inline_section=section;
  source.original_mip_plan=decoded->first;
  source.verified_gpu_mips=decoded->second;

  const auto dds=EncodeOriginalTextureAsNativeDds(source);
  const auto host=DecodeNativePcDds(hash,dds);
  assert(host.hash==hash && host.dxgi_format==87u);
  assert(host.width==8u && host.height==8u && host.mip_levels==2u);
  assert(host.subresources.size()==2u);
  assert(host.subresources[0].offset==148u);
  assert(host.subresources[0].size==256u);
  assert(host.subresources[1].width==4u && host.subresources[1].height==4u);
  assert(host.bytes.size()==148u+256u+64u);

  auto invalid=source;
  invalid.verified_gpu_mips.reset();
  bool rejected=false;
  try {(void)EncodeOriginalTextureAsNativeDds(invalid);}
  catch(const std::invalid_argument&) {rejected=true;}
  assert(rejected);

  invalid=source;
  invalid.pinned_usa_index=false;
  rejected=false;
  try {(void)EncodeOriginalTextureAsNativeDds(invalid);}
  catch(const std::invalid_argument&) {rejected=true;}
  assert(rejected);

  std::puts("[HULK/NATIVEPC-TEXTURE] verified original LFXT->linear DDS chain: PASS");
  return 0;
}
