#include "../native_port/src/eor_spirv_bank.h"
#include "../native_port/src/eor_spirv_literal_string.h"
#include <array>
#include "../native_port/src/eor_spirv_point_size.h"
#include "../native_port/src/eor_spirv_static_registers.h"
#include "../native_port/src/eor_spirv_clip_position.h"
#include "../native_port/src/eor_spirv_clip_row_proof.h"
#include "../native_port/src/eor_spirv_full_color_write.h"
#include "../native_port/src/eor_spirv_cube_gamma.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <string_view>
#include <stdexcept>
#include <source_location>
#include <cstdio>
#include <vector>
#include <thread>
using namespace hulk::eor::aot;
void Dword(std::vector<uint8_t>& out, uint32_t n) {
  for (unsigned i=0; i<4; ++i) out.push_back(uint8_t(n>>(i*8)));
}
void Record(std::vector<uint8_t>& out, uint8_t key, uint32_t stage) {
  for (unsigned i=0;i<32;++i)out.push_back(key);
  const std::vector<uint32_t> words{
      0x07230203u, 0x10500u, 1u, 12u, 0u,       // module header
      0x00020011u, 1u,                            // OpCapability Shader
      0x0003000eu, 0u, 1u,                        // OpMemoryModel
      0x0005000fu, stage==1?0u:4u, 1u, 0x6e69616du, 0u // OpEntryPoint "main"
  };
  Dword(out,stage);Dword(out,static_cast<uint32_t>(words.size()));
  for(uint32_t value:words)Dword(out,value);
}
std::vector<uint8_t> Bank(uint32_t expected,uint32_t compiled) {
  std::vector<uint8_t> out{'H','E','O','R','S','P','V','1'};
  Dword(out,expected);Dword(out,compiled);
  for(uint32_t i=0;i<compiled;++i) Record(out,uint8_t(i+1),i%2?2:1);
  return out;
}
void Write(const std::filesystem::path& p,const std::vector<uint8_t>& bytes){
  std::ofstream file(p,std::ios::binary|std::ios::trunc);
  file.write(reinterpret_cast<const char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
}
void Bad(std::function<void()> f,
         const std::source_location where=std::source_location::current()) {
  bool threw=false;
  try { f(); } catch(const std::invalid_argument&) { threw=true; }
  if(!threw) {
    std::fprintf(stderr,"Expected invalid_argument at %s:%u\n",
                 where.file_name(),where.line());
    std::abort();
  }
}
static void TestImplicitTextureSamples() {
  std::vector<uint32_t> module{0x07230203u,0x10000u,0,32,0};
  assert(!OnlyImplicitTextureSamples(module));
  module.insert(module.end(),{(5u<<16)|87u,1,2,3,4});
  assert(OnlyImplicitTextureSamples(module));
  for(uint32_t opcode=88;opcode<=107;++opcode) {
    auto unsafe=module;unsafe.push_back((1u<<16)|opcode);
    assert(!OnlyImplicitTextureSamples(unsafe));
  }
  auto mask=module;mask[5]=(6u<<16)|87u;mask.push_back(0);
  assert(OnlyImplicitTextureSamples(mask));
  mask.back()=1;assert(!OnlyImplicitTextureSamples(mask));
  module.pop_back();assert(!OnlyImplicitTextureSamples(module));
}
int main() {
  TestImplicitTextureSamples();
  {
    // Synthetic SSA dataflow, never a dump of the private source.
    std::vector<uint32_t> w{0x07230203u,0x10500u,0u,300u,0u};
    const auto emit=[&](uint32_t op,std::initializer_list<uint32_t> v){
      w.push_back((static_cast<uint32_t>(v.size()+1u)<<16u)|op);w.insert(w.end(),v);
    };
    const auto name=[&](uint32_t id,std::string_view text){
      std::vector<uint32_t> a(1u+(text.size()+4u)/4u);a[0]=id;
      for(size_t i=0;i<text.size();++i)a[1u+i/4u]|=uint32_t(static_cast<unsigned char>(text[i]))<<(8u*(i%4u));
      w.push_back((static_cast<uint32_t>(a.size()+1u)<<16u)|5u);w.insert(w.end(),a.begin(),a.end());
    };
    name(100u,"HulkVertexConstants");
    emit(11u,{97u,0x4c534c47u,0x6474732eu,0x3035342eu,0u}); // GLSL.std.450
    emit(71u,{101u,11u,0u});
    emit(22u,{1u,32u});emit(23u,{2u,1u,4u});emit(21u,{3u,32u,0u});
    emit(32u,{9u,2u,2u});emit(32u,{10u,3u,2u});emit(32u,{11u,1u,2u});
    emit(43u,{1u,25u,0u});emit(43u,{1u,26u,0x3f800000u});
    emit(43u,{3u,20u,0u});emit(43u,{3u,21u,11u});emit(43u,{3u,22u,12u});
    emit(43u,{3u,23u,13u});emit(43u,{3u,24u,14u});
    emit(59u,{9u,100u,2u});emit(59u,{10u,101u,3u});emit(59u,{11u,102u,1u});
    emit(54u,{99u,103u,0u,98u});emit(248u,{104u});emit(61u,{2u,40u,102u});
    for(uint32_t i=0;i<4u;++i) {
      emit(65u,{9u,50u+i,100u,20u,21u+i});emit(61u,{2u,60u+i,50u+i});
      emit(148u,{1u,70u+i,60u+i,40u});
    }
    emit(80u,{2u,80u,70u,71u,72u,73u});
    const auto store=w.size();emit(62u,{101u,80u});emit(253u,{});emit(56u,{});
    assert(ProveScalarClipRowScaling(w,11u));
    assert(!ProveScalarClipRowScaling(w,10u));
    auto bad=w;bad[store-4u]=71u;assert(!ProveScalarClipRowScaling(bad,11u));
    bad=w;bad.insert(bad.begin()+static_cast<std::ptrdiff_t>(store),{(3u<<16u)|62u,110u,70u});
    assert(!ProveScalarClipRowScaling(bad,11u));
    bad=w;bad.insert(bad.begin()+static_cast<std::ptrdiff_t>(store),{(2u<<16u)|249u,104u});
    assert(!ProveScalarClipRowScaling(bad,11u));
    bad=w;bad.insert(bad.begin()+static_cast<std::ptrdiff_t>(store),{(5u<<16u)|65u,9u,110u,101u,20u});
    assert(!ProveScalarClipRowScaling(bad,11u));
    bad=w;bad.insert(bad.begin()+static_cast<std::ptrdiff_t>(store),{(5u<<16u)|133u,1u,110u,70u,70u});
    assert(!ProveScalarClipRowScaling(bad,11u));
    // Only operations homogeneous in the actual row scale can be used.
    auto homogeneous=w;const auto compose=store-7u;
    const std::vector<uint32_t> max_zero{(7u<<16u)|12u,1u,90u,97u,40u,70u,25u};
    homogeneous.insert(homogeneous.begin()+static_cast<std::ptrdiff_t>(compose),max_zero.begin(),max_zero.end());
    homogeneous[compose+10u]=90u;
    assert(ProveScalarClipRowScaling(homogeneous,11u));
    homogeneous[compose+6u]=26u;
    const auto bad_ext=ProveScalarClipRowScaling(homogeneous,11u);
    assert(!bad_ext && bad_ext.opcode==12u && bad_ext.extended_opcode==40u);
    // OpUndef is a construction seed, never proof of an independent value.
    auto inserted=w;
    inserted.erase(inserted.begin()+static_cast<std::ptrdiff_t>(store),inserted.end());
    const std::vector<uint32_t> inserts{
      (3u<<16u)|1u,2u,120u,
      (6u<<16u)|82u,2u,121u,70u,120u,0u,
      (6u<<16u)|82u,2u,122u,71u,121u,1u,
      (6u<<16u)|82u,2u,123u,72u,122u,2u,
      (6u<<16u)|82u,2u,124u,73u,123u,3u,
      (3u<<16u)|62u,101u,124u,(1u<<16u)|253u,(1u<<16u)|56u};
    inserted.insert(inserted.end(),inserts.begin(),inserts.end());
    assert(ProveScalarClipRowScaling(inserted,11u));
    bad=inserted;bad[store+26u]=2u;assert(!ProveScalarClipRowScaling(bad,11u));
    // A real selection may merge position values as long as its condition
    // and every other output are independent of the two scaled rows.
    auto branch=w;branch.erase(branch.begin()+static_cast<std::ptrdiff_t>(store),branch.end());
    const std::vector<uint32_t> cfg{
      (3u<<16u)|247u,113u,0u,(4u<<16u)|250u,200u,111u,112u,
      (2u<<16u)|248u,111u,(2u<<16u)|249u,113u,
      (2u<<16u)|248u,112u,(2u<<16u)|249u,113u,
      (2u<<16u)|248u,113u,(7u<<16u)|245u,2u,114u,80u,111u,80u,112u,
      (3u<<16u)|62u,101u,114u,(1u<<16u)|253u,(1u<<16u)|56u};
    branch.insert(branch.end(),cfg.begin(),cfg.end());
    assert(ProveScalarClipRowScaling(branch,11u));
    bad=branch;bad[store+4u]=70u;assert(!ProveScalarClipRowScaling(bad,11u));
    bad=branch;bad[store+10u]=104u;assert(!ProveScalarClipRowScaling(bad,11u));
    bad=branch;bad[store+22u]=60u;assert(!ProveScalarClipRowScaling(bad,11u));
    bad=branch;bad.erase(bad.begin()+static_cast<std::ptrdiff_t>(store+9u),
                         bad.begin()+static_cast<std::ptrdiff_t>(store+11u));
    bad.insert(bad.begin()+static_cast<std::ptrdiff_t>(store+9u),(1u<<16u)|253u);
    assert(!ProveScalarClipRowScaling(bad,11u));
  }
  {
    Blob candidate,audited;
    candidate.spirv={0x07230203u,0x10500u,0u,32u,0u,
      (3u<<16)|14u,0u,1u,(5u<<16)|15u,0u,1u,0x6e69616du,0u};
    audited.spirv=candidate.spirv;
    assert(!SameAuditedWorldViewProgram(candidate,audited));
    audited.scalar_verified_world_view_position=true;
    assert(SameAuditedWorldViewProgram(candidate,audited));
    candidate.spirv.insert(candidate.spirv.begin()+5,{(3u<<16)|3u,2u,450u});
    assert(SameAuditedWorldViewProgram(candidate,audited));
    candidate.spirv.insert(candidate.spirv.begin()+5,{(3u<<16)|5u,1u,0x78u});
    assert(!SameAuditedWorldViewProgram(candidate,audited));
    candidate.spirv=audited.spirv;
    candidate.spirv.push_back((4u<<16)|8u);
    assert(!SameAuditedWorldViewProgram(candidate,audited));
    candidate.spirv=audited.spirv;
    candidate.spirv.back()^=1u;
    assert(!SameAuditedWorldViewProgram(candidate,audited));
    candidate.spirv=audited.spirv;candidate.stage=Stage::Pixel;
    assert(!SameAuditedWorldViewProgram(candidate,audited));
    candidate.stage=Stage::Vertex;candidate.spirv.clear();audited.spirv.clear();
    assert(!SameAuditedWorldViewProgram(candidate,audited));
  }
  {
    // Minimal sampled-image instruction shape: a texture-only fragment
    // program need not declare GLSL.std.450 or OpTypeBool itself.
    const std::vector<uint32_t> source{0x07230203u,0x10500u,0,32,0,
      (2u<<16)|17u,1,(3u<<16)|14u,0,1,
      (7u<<16)|5u,5,0x6b6c7548u,0x74786554u,0x32657275u,0x30735f44u,0u,
      (3u<<16)|22u,2,32,(4u<<16)|23u,3,2,4,
      (5u<<16)|54u,6,1,0,7,(2u<<16)|248u,8,
      (4u<<16)|61u,4,9,5,(5u<<16)|86u,10,11,9,12,
      (5u<<16)|87u,3,13,11,14,(1u<<16)|253u,(1u<<16)|56u};
    const auto lowered=LowerOriginalCubeGamma(source,1u);
    bool imported=false,boolean=false,constructed=false;
    for(size_t i=5;i<lowered.size();i+=lowered[i]>>16) {
      const auto op=lowered[i]&65535u;
      if(op==11)imported=true;
      if(op==14)assert(imported);
      if(op==20)boolean=true;
      if(op==54)assert(boolean);
      if(op==80 && lowered[i+2]==13u)constructed=true;
    }
    assert(imported && boolean && constructed && lowered[3]>source[3]);
    // Component G of declared slot 0 is valid; slot 1 is absent and must fail.
    Bad([&]{(void)LowerOriginalCubeGamma(source,uint64_t{1}<<4u);});
    assert(LowerOriginalCubeGamma(source,0u)==source);
    auto query=source;
    // Same authenticated sampled image, but the result is a LOD query.
    for(size_t i=5;i<query.size();i+=query[i]>>16)
      if((query[i]&65535u)==87u)query[i]=(5u<<16)|105u;
    const auto lod=LowerOriginalCubeGamma(query,1u);
    bool found_query=false;
    for(size_t i=5;i<lod.size();i+=lod[i]>>16) {
      const auto op=lod[i]&65535u;
      if(op==105u)found_query=lod[i+2]==13u;
      assert(op!=80u); // no color reconstruction for a LOD-only program
    }
    assert(found_query);
    // A direct image fetch on the same gamma slot must not be accepted
    // merely because a different instruction sampled that slot correctly.
    auto unsupported=source;
    unsupported.insert(unsupported.end()-2,{(5u<<16)|95u,3u,15u,9u,14u});
    Bad([&]{(void)LowerOriginalCubeGamma(unsupported,1u);});
  }
  {
    // Synthetic SPIR-V interface/control flow, no original shader bytes.
    const std::vector<uint32_t> base{0x07230203u,0x10500u,0,64,0,
      (6u<<16)|15u,4,1,0x6e69616du,0,5,
      (4u<<16)|71u,5,30,0,
      (3u<<16)|22u,2,32,
      (4u<<16)|23u,3,2,4,
      (4u<<16)|32u,4,3,3,
      (4u<<16)|59u,4,5,3,
      (5u<<16)|54u,6,1,0,7,
      (2u<<16)|248u,8};
    auto all=base;
    all.insert(all.end(),{(3u<<16)|62u,5,9,(1u<<16)|253u,(1u<<16)|56u});
    assert(ScalarGuaranteedFullOutput(all,false));
    auto missing=base;
    missing.insert(missing.end(),{(1u<<16)|253u,(1u<<16)|56u});
    assert(!ScalarGuaranteedFullOutput(missing,false));
    auto branch=base;
    branch.insert(branch.end(),{(4u<<16)|250u,10,11,12,
      (2u<<16)|248u,11,(3u<<16)|62u,5,9,(1u<<16)|253u,
      (2u<<16)|248u,12,(1u<<16)|253u,(1u<<16)|56u});
    assert(!ScalarGuaranteedFullOutput(branch,false));
    branch.insert(branch.end()-2,{(3u<<16)|62u,5,9});
    assert(ScalarGuaranteedFullOutput(branch,false));
    auto killed=all;killed.insert(killed.end()-2,(1u<<16)|5380u);
    assert(!ScalarGuaranteedFullOutput(killed,false));
    auto loop=base;
    loop.insert(loop.end(),{(2u<<16)|249u,8,(1u<<16)|56u});
    assert(!ScalarGuaranteedFullOutput(loop,false));
    auto sample_mask=all;
    sample_mask[5]=(7u<<16)|15u;
    sample_mask.insert(sample_mask.begin()+11,20u);
    sample_mask.insert(sample_mask.begin()+12,{(4u<<16)|71u,20,11,20,(4u<<16)|59u,4,20,3});
    assert(!ScalarGuaranteedFullOutput(sample_mask,false));
    assert(!ScalarGuaranteedFullOutput(sample_mask,false,true,true));
    // Draw 465 of the original private #318 post chain has color AND
    // FragDepth. Depth output is not a coverage mask. The extra opt-in
    // is valid only after the caller's nonrejecting depth/stencil proof.
    auto depth=all;
    depth[5]=(7u<<16)|15u;
    depth.insert(depth.begin()+11,20u);
    depth.insert(depth.begin()+12,{(3u<<16)|16u,1,12,
      (4u<<16)|71u,20,11,22});
    const auto function=std::find(depth.begin(),depth.end(),(5u<<16)|54u);
    assert(function!=depth.end());
    depth.insert(function,{(4u<<16)|32u,21,3,2,(4u<<16)|59u,21,20,3});
    depth.insert(depth.end()-2,{(3u<<16)|62u,20,22u});
    assert(!ScalarGuaranteedFullOutput(depth,false,true));
    assert(ScalarGuaranteedFullOutput(depth,false,true,true));
    auto no_depth_store=depth;
    no_depth_store.erase(no_depth_store.end()-5,no_depth_store.end()-2);
    assert(!ScalarGuaranteedFullOutput(no_depth_store,false,true,true));
    auto branch_depth=depth;
    const auto label=std::find(branch_depth.begin(),branch_depth.end(),(2u<<16)|248u);
    assert(label!=branch_depth.end());
    branch_depth.erase(label+2,branch_depth.end());
    branch_depth.insert(branch_depth.end(),{(4u<<16)|250u,10,11,12,
      (2u<<16)|248u,11,(3u<<16)|62u,5,9,(3u<<16)|62u,20,22,
      (1u<<16)|253u,(2u<<16)|248u,12,(3u<<16)|62u,5,9,
      (1u<<16)|253u,(1u<<16)|56u});
    assert(!ScalarGuaranteedFullOutput(branch_depth,false,true,true));
    branch_depth.insert(branch_depth.end()-2,{(3u<<16)|62u,20,22});
    assert(ScalarGuaranteedFullOutput(branch_depth,false,true,true));
    auto wrong_depth=depth;
    for(size_t i=5;i<wrong_depth.size();i+=wrong_depth[i]>>16)
      if((wrong_depth[i]&65535u)==16u)wrong_depth[i+2]=7u;
    assert(!ScalarGuaranteedFullOutput(wrong_depth,false,true,true));
    wrong_depth=depth;
    for(size_t i=5;i<wrong_depth.size();i+=wrong_depth[i]>>16)
      if((wrong_depth[i]&65535u)==32u && wrong_depth[i+1]==21u)
        wrong_depth[i+3]=3u;
    assert(!ScalarGuaranteedFullOutput(wrong_depth,false,true,true));
    auto depth_kill=depth;
    depth_kill.insert(depth_kill.end()-2,(1u<<16)|5380u);
    assert(!ScalarGuaranteedFullOutput(depth_kill,false,true,true));
    // A conditional alpha-kill is unreachable only under the exact
    // host scalar UBO layout and the actual zero-flags Draw state.
    auto flags=base;
    const std::vector<uint32_t> uniform{
      (7u<<16)|5u,30,0x6b6c7548u,0x72616853u,0x6f436465u,0x6174736eu,0x0073746eu,
      (4u<<16)|71u,30,34,2,(4u<<16)|71u,30,33,0,
      (4u<<16)|21u,21,32,0,(2u<<16)|20u,22,
      (7u<<16)|30u,23,21,21,21,2,21,
      (5u<<16)|72u,23,4,35,20,
      (4u<<16)|32u,24,2,23,(4u<<16)|32u,25,2,21,
      (4u<<16)|59u,24,30,2,
      (4u<<16)|43u,21,26,4,(4u<<16)|43u,21,27,2,(4u<<16)|43u,21,28,0};
    flags.insert(flags.end()-7,uniform.begin(),uniform.end());
    flags.insert(flags.end(),{(5u<<16)|65u,25,31,30,26,
      (4u<<16)|61u,21,32,31,(5u<<16)|199u,21,33,32,27,
      (5u<<16)|171u,22,34,33,28,(4u<<16)|250u,34,11,12,
      (2u<<16)|248u,11,(1u<<16)|252u,
      (2u<<16)|248u,12,(3u<<16)|62u,5,9,(1u<<16)|253u,(1u<<16)|56u});
    assert(!ScalarGuaranteedFullOutput(flags,false));
    assert(ScalarGuaranteedFullOutput(flags,false,true));
    auto wrong_offset=flags;
    for(size_t i=5;i<wrong_offset.size();i+=wrong_offset[i]>>16)
      if((wrong_offset[i]&65535u)==72u)wrong_offset[i+4]=16u;
    assert(!ScalarGuaranteedFullOutput(wrong_offset,false,true));
  }
  assert(DecodeTerminalSpirvString(std::array<uint32_t,2>{0x6e69616du,0})=="main");
  assert(DecodeTerminalSpirvString(std::array<uint32_t,1>{0x00636261u})=="abc");
  assert(!DecodeTerminalSpirvString(std::array<uint32_t,1>{0x64636261u}));
  assert(!DecodeTerminalSpirvString(std::array<uint32_t,1>{0x78006162u}));
  assert(!DecodeTerminalSpirvString(std::array<uint32_t,2>{0x00000061u,0}));
  assert(!DecodeTerminalSpirvString({}));

  {
    // Minimal synthetic instruction stream, no copyrighted program.
    std::vector<uint32_t> point{0x07230203u,0x10000u,0,16,0,
        (4u<<16)|15u,0,1,0,
        (4u<<16)|71u,5,11,1,
        (4u<<16)|59u,2,5,3,
        (3u<<16)|62u,5,6};
    assert(HasOriginalPointSizeOutput(point));
    point.back()=7;assert(HasOriginalPointSizeOutput(point));
    point[point.size()-2]=4;assert(!HasOriginalPointSizeOutput(point));
    point[point.size()-2]=5;point[16]=1;assert(!HasOriginalPointSizeOutput(point));
    point[16]=3;point.pop_back();assert(!HasOriginalPointSizeOutput(point));
  }
  {
    // Flattened DXC fragment output: one float4 at location zero.
    const std::vector<uint32_t> rt0{0x07230203u,0x10500u,0,16,0,
        (6u<<16)|15u,4,1,0x6e69616du,0,5,
        (4u<<16)|71u,5,30,0,
        (3u<<16)|22u,2,32,
        (4u<<16)|23u,3,2,4,
        (4u<<16)|32u,4,3,3,
        (4u<<16)|59u,4,5,3};
    assert(HasOnlyRt0FragmentOutputs(rt0));
    auto unused=rt0;
    unused.insert(unused.end(),{(4u<<16)|71u,6u,30u,1u,(4u<<16)|59u,4u,6u,3u});
    assert(OriginalFragmentOutputMask(unused)==15u);
    auto active=unused;active[5]=(7u<<16)|15u;active.insert(active.begin()+11,6u);
    assert(OriginalFragmentOutputMask(active)==255u);
    for(const uint32_t invalid:{0u,5u,15u,16u}) {
      auto bad=active;bad[11]=invalid;
      assert(!OriginalFragmentOutputMask(bad));
    }
    auto missing=active;missing[7]=16u;
    assert(!OriginalFragmentOutputMask(missing));
    auto no_color=rt0;no_color[5]=(5u<<16)|15u;no_color.erase(no_color.begin()+10);
    assert(OriginalFragmentOutputMask(no_color)==0u);
    auto mrt=rt0;mrt[14]=1;
    assert(!HasOnlyRt0FragmentOutputs(mrt));
    assert(OriginalFragmentOutputMask(mrt)==0x00f0u);
    auto four=rt0;four[5]=(9u<<16)|15u;four.insert(four.begin()+11,{6,7,8});
    for(uint32_t slot=1;slot<4;++slot)
      four.insert(four.end(),{(4u<<16)|71u,5u+slot,30u,slot,(4u<<16)|59u,4u,5u+slot,3u});
    assert(OriginalFragmentOutputMask(four)==0xffffu);
    Blob all{Stage::Pixel,four};
    assert(SupportsOriginalScalarFragmentInterface(all));
    assert(SupportsOriginalColorWriteMask(0xffffu,all,4));
    assert(!SupportsOriginalColorWriteMask(0xffffu,all,3));
    assert(SupportsOriginalColorWriteMask(0x0fffu,all,3));
    assert(!SupportsOriginalColorWriteMask(0xffffu,all,5));
    auto duplicate=four;duplicate[duplicate.size()-5]=0;
    assert(!OriginalFragmentOutputMask(duplicate));
    auto outside=rt0;outside[14]=4;
    assert(!OriginalFragmentOutputMask(outside));
    Blob original_pixel{Stage::Pixel,mrt};
    assert(SupportsOriginalScalarFragmentInterface(original_pixel));
    assert(!SupportsOriginalScalarFragmentInterface(Blob{Stage::Pixel,outside}));
    assert(!SupportsOriginalScalarFragmentInterface(Blob{Stage::Vertex,rt0}));
    assert(SupportsOriginalRt0WriteMask(0x000fu,original_pixel));
    assert(SupportsOriginalRt0WriteMask(0u,original_pixel));
    assert(!SupportsOriginalRt0WriteMask(0x00ffu,original_pixel));
    assert(!SupportsOriginalRt0WriteMask(0x10000u,original_pixel));
    Blob scalar_pixel{Stage::Pixel,rt0};
    assert(SupportsOriginalRt0WriteMask(0xffffu,scalar_pixel));
    scalar_pixel.scalar_rt0_only=false;
    assert(!SupportsOriginalRt0WriteMask(0xffffu,scalar_pixel));
    scalar_pixel.scalar_rt0_only=true;
    assert(SupportsOriginalRt0WriteMask(0xfff0u,scalar_pixel));
    scalar_pixel.stage=Stage::Vertex;
    assert(!SupportsOriginalRt0WriteMask(0xfu,scalar_pixel));
    auto dual=rt0;dual.insert(dual.end(),{(4u<<16)|71u,5,32,1});
    assert(!HasOnlyRt0FragmentOutputs(dual));
    auto depth=rt0;depth[13]=11;depth[14]=22;
    assert(HasOnlyRt0FragmentOutputs(depth));
    auto unknown=rt0;unknown[13]=0;
    assert(!HasOnlyRt0FragmentOutputs(unknown));
    auto malformed=rt0;malformed.pop_back();
    assert(!HasOnlyRt0FragmentOutputs(malformed));
  }
  {
    // Exact scalar clip position: X,Y,Z copied, W replaced with 1.
    // The permissive proof must never change the default fullscreen proof.
    const std::vector<uint32_t> unit_w{0x07230203u,0x10500u,0,32,0,
      (6u<<16)|5u,8,0x762e6e69u,0x412e7261u,0x49525454u,0x00003042u,
      (4u<<16)|71u,8,30,0,(4u<<16)|71u,9,11,0,
      (3u<<16)|22u,2,32,(4u<<16)|23u,3,2,4,
      (4u<<16)|32u,4,1,3,(4u<<16)|32u,5,3,3,
      (4u<<16)|59u,4,8,1,(4u<<16)|59u,5,9,3,
      (4u<<16)|43u,2,10,0x3f800000u,
      (4u<<16)|61u,3,11,8,
      (6u<<16)|82u,3,12,10,11,3,
      (3u<<16)|62u,9,12};
    assert(!ScalarPreservesClipXYW(unit_w));
    assert(ScalarPreservesClipXYW(unit_w,false,true));
    auto changed=unit_w;changed[changed.size()-4]=0u;
    assert(!ScalarPreservesClipXYW(changed,false,true)); // X overwritten
    auto zero=unit_w;
    for(size_t i=5;i<zero.size();i+=zero[i]>>16)
      if((zero[i]&65535u)==43u)zero[i+3]=0u;
    assert(!ScalarPreservesClipXYW(zero,false,true));
    // Exact frontend float2/float3 input with explicit homogeneous W.
    for(uint32_t width:{2u,3u}) {
      auto compact=unit_w;
      for(size_t i=5;i<compact.size();i+=compact[i]>>16) {
        if((compact[i]&65535u)==32u && compact[i+1]==4u)compact[i+3]=13u;
        if((compact[i]&65535u)==61u && compact[i+2]==11u)compact[i+1]=13u;
      }
      compact.insert(compact.begin()+5+6+4+4+3+4,{(4u<<16)|23u,13u,2u,width});
      compact.erase(compact.end()-9,compact.end()-3);
      if(width==2u)
        compact.insert(compact.end()-3,{(6u<<16)|80u,3u,12u,11u,10u,10u});
      else
        compact.insert(compact.end()-3,{(5u<<16)|80u,3u,12u,11u,10u});
      assert(!ScalarPreservesClipXYW(compact));
      assert(ScalarPreservesClipXYW(compact,false,true));
      auto wrong=compact;
      wrong[wrong.size()-4]=11u; // invalid vector length, not homogeneous W
      assert(!ScalarPreservesClipXYW(wrong,false,true));
    }
    // An unrelated float2 may be unknown, while all selected lanes come
    // from the second, known float4. Its size must not be guessed.
    auto shuffle=unit_w;
    shuffle.insert(shuffle.begin()+5+6+4+4+3+4,{(4u<<16)|23u,13u,2u,2u});
    shuffle.insert(shuffle.end()-3,{(3u<<16)|1u,13u,14u,
        (9u<<16)|79u,3u,15u,14u,12u,2u,3u,4u,5u});
    shuffle.back()=15u;
    assert(ScalarPreservesClipXYW(shuffle,false,true));
    auto unknown_lane=shuffle;
    unknown_lane[unknown_lane.size()-7]=0u;
    assert(!ScalarPreservesClipXYW(unknown_lane,false,true));
    auto invalid_lane=shuffle;
    invalid_lane[invalid_lane.size()-4]=6u;
    assert(!ScalarPreservesClipXYW(invalid_lane,false,true));
    // Subtracting zero and dividing by one preserve exact clip coordinates.
    auto arithmetic=unit_w;
    arithmetic.insert(arithmetic.end()-3,{(3u<<16)|46u,3u,14u});
    arithmetic.insert(arithmetic.end()-3,{(7u<<16)|44u,3u,15u,10u,10u,10u,10u,
        (5u<<16)|131u,3u,16u,12u,14u,(5u<<16)|136u,3u,17u,16u,15u});
    arithmetic.back()=17u;
    assert(ScalarPreservesClipXYW(arithmetic,false,true));
    // A fused identity scale/add in translated frontend VS code must
    // not force a perspective matrix for an already-clip-space draw.
    auto fused=arithmetic;
    fused.insert(fused.begin()+5,{(6u<<16)|11u,20u,
        0x4c534c47u,0x6474732eu,0x3035342eu,0u}); // GLSL.std.450
    fused.insert(fused.end()-3,{(8u<<16)|12u,3u,21u,20u,50u,17u,15u,14u});
    fused.back()=21u;
    assert(ScalarPreservesClipXYW(fused,false,true));
    assert(!ScalarPreservesClipXYW(fused)); // unit W still needs live proof
    auto non_neutral=fused;
    non_neutral[non_neutral.size()-4]=15u; // add one
    assert(!ScalarPreservesClipXYW(non_neutral,false,true));
    auto no_import=fused;
    no_import[no_import.size()-8]=19u; // not the declared GLSL import
    assert(!ScalarPreservesClipXYW(no_import,false,true));
    auto reversed=fused;
    std::swap(reversed[reversed.size()-6],reversed[reversed.size()-5]);
    assert(ScalarPreservesClipXYW(reversed,false,true));
    // Only depth may merge different, independently bounded lanes.
    // XYW must retain their exact provenance even with the depth gate.
    auto depth_select=unit_w;
    depth_select.insert(depth_select.end()-3,{
        (4u<<16)|43u,2u,30u,0x3f000000u,
        (6u<<16)|82u,3u,31u,30u,12u,2u,
        (6u<<16)|169u,3u,32u,33u,12u,31u});
    depth_select.back()=32u;
    assert(ScalarPreservesClipXYW(depth_select,true,true));
    auto bad_depth=depth_select;
    // Replace .5 with 2: one alternative can lie beyond clip W.
    for(size_t k=5;k<bad_depth.size();k+=bad_depth[k]>>16)
      if((bad_depth[k]&65535u)==43u && bad_depth[k+2]==30u)bad_depth[k+3]=0x40000000u;
    assert(!ScalarPreservesClipXYW(bad_depth,true,true));
    auto bad_xy=depth_select;
    for(size_t k=5;k<bad_xy.size();k+=bad_xy[k]>>16)
      if((bad_xy[k]&65535u)==82u && bad_xy[k+2]==31u)bad_xy[k+5]=0u;
    assert(!ScalarPreservesClipXYW(bad_xy,true,true));
    auto clamped=depth_select;
    clamped.insert(clamped.begin()+5,{(6u<<16)|11u,20u,
        0x4c534c47u,0x6474732eu,0x3035342eu,0u});
    clamped.insert(clamped.end()-3,{
        (5u<<16)|81u,2u,34u,32u,2u,
        (4u<<16)|43u,2u,35u,0u,
        (8u<<16)|12u,2u,36u,20u,43u,34u,35u,10u,
        (6u<<16)|82u,3u,37u,36u,32u,2u});
    clamped.back()=37u;
    assert(ScalarPreservesClipXYW(clamped,true,true));
  }
  const auto p=std::filesystem::temp_directory_path()/"hulk_eor_shaderbank_synthetic.bin";
  auto data=Bank(2,2);Write(p,data);
  ShaderBank bank;bank.Load(p);
  assert(bank.size()==2 && bank.expected()==2 && bank.HasFullArchiveCoverage());
  Digest one{};one.fill(1);
  const auto* vertex=bank.Find(one,Stage::Vertex);
  assert(vertex && vertex->scalar_register_reads.has_value());
  assert(*vertex->scalar_register_reads==AnalyzeScalarRegisterReads(vertex->spirv));
  assert(vertex->scalar_preserves_clip_xyw.has_value());
  assert(*vertex->scalar_preserves_clip_xyw==ScalarPreservesClipXYW(vertex->spirv));
  assert(vertex->scalar_unit_w_clip_program.has_value());
  assert(*vertex->scalar_unit_w_clip_program==SupportsOriginalUnitWClipProgram(Blob{Stage::Vertex,vertex->spirv}));
  assert(vertex->scalar_fullscreen_vertex.has_value());
  assert(*vertex->scalar_fullscreen_vertex==OriginalFullscreenVertexProof(Blob{Stage::Vertex,vertex->spirv}));
  assert(!vertex->scalar_fullscreen_pixel.has_value());
  assert(vertex->scalar_rect_fullscreen_depth.has_value());
  assert(*vertex->scalar_rect_fullscreen_depth==OriginalRectFullscreenDepthProof(Blob{Stage::Vertex,vertex->spirv}));
  assert(!OriginalFullscreenPixelProof(*vertex));
  assert(!bank.Find(one,Stage::Pixel));
  Digest two{};two.fill(2);
  assert(bank.Find(two,Stage::Pixel) && bank.Find(two,Stage::Pixel)->spirv.size()==15);
  assert(!bank.Find(two,Stage::Pixel)->scalar_register_reads.has_value());
  assert(!bank.Find(two,Stage::Pixel)->scalar_unit_w_clip_program.has_value());
  assert(!SupportsOriginalUnitWClipProgram(*bank.Find(two,Stage::Pixel)));
  const auto* pixel=bank.Find(two,Stage::Pixel);
  assert(pixel->scalar_fullscreen_pixel.has_value());
  assert(*pixel->scalar_fullscreen_pixel==OriginalFullscreenPixelProof(Blob{Stage::Pixel,pixel->spirv}));
  assert(!pixel->scalar_fullscreen_vertex.has_value());
  assert(!pixel->scalar_rect_fullscreen_depth.has_value());
  assert(!OriginalRectFullscreenDepthProof(*pixel));
  assert(!OriginalFullscreenVertexProof(*pixel).admitted);
  // Concurrent first reflection must publish one immutable shared owner.
  // Keep every reference alive so pointer equality cannot be allocator reuse.
  std::array<SpirvImageCache::Value,16> results{};
  std::atomic<bool> start=false;
  std::vector<std::thread> readers;
  for(size_t i=0;i<results.size();++i)readers.emplace_back([&,i] {
    while(!start.load(std::memory_order_acquire))std::this_thread::yield();
    results[i]=bank.Images(one,Stage::Vertex);
  });
  start.store(true,std::memory_order_release);
  for(auto& reader:readers)reader.join();
  for(const auto& result:results)assert(result && result==results.front());
  const auto images=bank.Images(one,Stage::Vertex);
  assert(images==results.front());
  Blob copy=*vertex;
  assert(!copy.cached_images.Load());
  copy.cached_images=vertex->cached_images;
  assert(!copy.cached_images.Load());
  assert(images && images->empty());
  assert(bank.Images(one,Stage::Vertex)==images);
  const auto pixel_images=bank.Images(two,Stage::Pixel);
  assert(pixel_images && pixel_images!=images && pixel_images->empty());
  Bad([&]{(void)bank.Images(one,Stage::Pixel);});
  // A new successful load derives its own evidence; no SHA/address cache
  // survives an AOT generation or trusts caller-provided mutable bytecode.
  // First OpCapability word starts at the first record's 5-word header end.
  // Changing its wordcount to zero must be rejected before any Vulkan upload.
  auto damaged=data;
  damaged[16+40+5*4+2]=0;
  damaged[16+40+5*4+3]=0;
  Write(p,damaged);Bad([&]{bank.Load(p);});
  assert(bank.size()==2 && bank.HasFullArchiveCoverage());
  // A structurally well-formed fragment entry point cannot substitute a VS.
  damaged=Bank(2,2);
  damaged[16+40+11*4]=4; // first entry's execution model: Fragment, not Vertex
  Write(p,damaged);Bad([&]{bank.Load(p);});
  assert(bank.Find(one,Stage::Vertex));
  // The Vulkan module loader explicitly requests EntryPoint="main".
  // A different entry name or a hidden NUL in interface IDs must fail
  // source preflight, before any driver PSO compilation.
  damaged=Bank(2,2);
  damaged[16+40+13*4]='x'; // first entry name "main" -> "xain"
  Write(p,damaged);Bad([&]{bank.Load(p);});
  damaged=Bank(2,2);
  damaged[16+40+14*4]=1; // missing exact trailing NUL word
  Write(p,damaged);Bad([&]{bank.Load(p);});
  // Duplicate OpEntryPoint main in one module is ambiguous even if stage
  // matches and the driver could otherwise choose one arbitrarily.
  damaged=Bank(1,1);
  damaged[16+36]=20; // first module word count: 15 -> 20
  for(uint32_t value:{0x0005000fu,0u,1u,0x6e69616du,0u})
    Dword(damaged,value);
  Write(p,damaged);Bad([&]{bank.Load(p);});
  damaged=Bank(2,2);damaged.pop_back();Write(p,damaged);
  Bad([&]{bank.Load(p);});assert(bank.size()==2);
  damaged=Bank(2,2);damaged[0]='X';Write(p,damaged);Bad([&]{bank.Load(p);});
  damaged=Bank(1,2);Write(p,damaged);Bad([&]{bank.Load(p);});
  damaged=Bank(2,2);
  for(unsigned i=0;i<32;++i)damaged[16+100+i]=1; // second SHA duplicates first
  Write(p,damaged);Bad([&]{bank.Load(p);});
  damaged=Bank(3,2);Write(p,damaged);bank.Load(p);
  assert(bank.size()==2 && !bank.HasFullArchiveCoverage());
  const auto reloaded_images=bank.Images(one,Stage::Vertex);
  assert(reloaded_images && reloaded_images!=images && reloaded_images->empty());
  std::filesystem::remove(p);
}
