#pragma once
#include "../native_port/src/eor_spirv_sample_depth20e4.h"
#include "../native_port/src/eor_depth20e4_mode.h"
#include "../native_port/src/eor_spirv_depth20e4_resolve.h"
#include "eor_spirv_source_metadata_test.h"
#include <cassert>

namespace hulk::eor::aot::depth20e4test {
using Words=std::vector<uint32_t>;
inline void Emit(Words& words,uint32_t op,std::initializer_list<uint32_t> args) {
  words.push_back((uint32_t(args.size()+1u)<<16u)|op);
  words.insert(words.end(),args.begin(),args.end());
}
inline Words Fragment(bool explicit_depth,bool early=false,bool read_output=false) {
  Words w{0x07230203u,0x10000u,0u,20u,0u};
  Emit(w,17,{1});Emit(w,14,{0,1});
  if(explicit_depth)Emit(w,15,{4,1,0x6e69616d,0,7});
  else Emit(w,15,{4,1,0x6e69616d,0});
  Emit(w,16,{1,7});
  if(early)Emit(w,16,{1,9});
  if(explicit_depth){Emit(w,16,{1,12});Emit(w,71,{7,11,22});}
  Emit(w,19,{2});Emit(w,33,{3,2});
  if(explicit_depth) {
    Emit(w,22,{4,32});Emit(w,32,{5,3,4});
    Emit(w,43,{4,6,0x3f000004});Emit(w,59,{5,7,3});
  }
  Emit(w,54,{2,1,0,3});Emit(w,248,{8});
  if(explicit_depth) {
    Emit(w,62,{7,6});
    if(read_output)Emit(w,61,{4,9,7});
  }
  Emit(w,253,{});Emit(w,56,{});
  return w;
}
inline Words Vertex() {
  Words w{0x07230203u,0x10000u,0u,14u,0u};
  Emit(w,17,{1});Emit(w,14,{0,1});Emit(w,15,{0,1,0x6e69616d,0,8,9});
  Emit(w,71,{8,30,0});Emit(w,71,{9,11,0});
  Emit(w,19,{2});Emit(w,22,{3,32});Emit(w,23,{4,3,4});Emit(w,32,{5,1,4});
  Emit(w,32,{6,3,4});Emit(w,33,{7,2});Emit(w,59,{5,8,1});Emit(w,59,{6,9,3});
  Emit(w,54,{2,1,0,7});Emit(w,248,{10});Emit(w,61,{4,11,8});Emit(w,62,{9,11});
  Emit(w,253,{});Emit(w,56,{});return w;
}
// Mirrors the standalone Vulkan readback fixture: pass clip X as a
// varying and discard at X > -0.2, a threshold inside a 4x sample grid.
inline Words VertexVarying() {
  Words w{0x07230203u,0x10000u,0u,20u,0u};
  Emit(w,17,{1});Emit(w,14,{0,1});Emit(w,15,{0,1,0x6e69616d,0,8,9,13});
  Emit(w,71,{8,30,0});Emit(w,71,{9,11,0});Emit(w,71,{13,30,0});
  Emit(w,19,{2});Emit(w,22,{3,32});Emit(w,23,{4,3,4});Emit(w,32,{5,1,4});
  Emit(w,32,{6,3,4});Emit(w,33,{7,2});Emit(w,32,{12,3,3});
  Emit(w,59,{5,8,1});Emit(w,59,{6,9,3});Emit(w,59,{12,13,3});
  Emit(w,54,{2,1,0,7});Emit(w,248,{10});Emit(w,61,{4,11,8});Emit(w,62,{9,11});
  Emit(w,81,{3,14,11,0});Emit(w,62,{13,14});Emit(w,253,{});Emit(w,56,{});return w;
}
inline Words FragmentVarying(bool flat=false,bool centroid=false) {
  Words w{0x07230203u,0x10000u,0u,24u,0u};
  Emit(w,17,{1});Emit(w,14,{0,1});Emit(w,15,{4,1,0x6e69616d,0,7});Emit(w,16,{1,7});
  Emit(w,71,{7,30,0});if(flat)Emit(w,71,{7,14});if(centroid)Emit(w,71,{7,16});
  Emit(w,19,{2});Emit(w,33,{3,2});Emit(w,22,{4,32});Emit(w,20,{5});Emit(w,32,{6,1,4});
  Emit(w,43,{4,8,0xbe4ccccd});Emit(w,59,{6,7,1});Emit(w,54,{2,1,0,3});Emit(w,248,{9});
  Emit(w,61,{4,10,7});Emit(w,186,{5,11,10,8});Emit(w,247,{13,0});Emit(w,250,{11,12,13});
  Emit(w,248,{12});Emit(w,252,{});Emit(w,248,{13});Emit(w,253,{});Emit(w,56,{});return w;
}
// The texture contents select a discard threshold. A read-only texel
// fetch and explicit mip sample must preserve the source binding and SSA.
inline Words FragmentTexture(bool sampling,bool implicit=false,bool storage=false,bool wide=false,bool derivative=false) {
  Words w{0x07230203,0x10000,0,40,0};
  Emit(w,17,{1});Emit(w,14,{0,1});Emit(w,15,{4,1,0x6e69616d,0,7});Emit(w,16,{1,7});
  Emit(w,71,{7,30,0});Emit(w,71,{22,34,0});Emit(w,71,{22,33,sampling?1u:0u});
  Emit(w,19,{2});Emit(w,33,{3,2});Emit(w,22,{4,32});Emit(w,20,{5});Emit(w,32,{6,1,4});
  Emit(w,21,{14,32,1});Emit(w,23,{15,14,2});Emit(w,23,{16,4,2});Emit(w,23,{17,4,4});
  Emit(w,25,{18,4,1,0,0,0,storage?2u:1u,storage?3u:0u});
  if(sampling)Emit(w,27,{19,18});
  Emit(w,32,{20,0,sampling?19u:18u});
  Emit(w,43,{14,23,0});Emit(w,43,{4,24,0x3f000000});Emit(w,43,{4,25,0x3f800000});Emit(w,43,{4,31,wide?0x40000000u:0x3f000000u});
  Emit(w,44,{15,26,23,23});Emit(w,44,{16,27,24,24});
  Emit(w,59,{6,7,1});Emit(w,59,{20,22,0});
  Emit(w,54,{2,1,0,3});Emit(w,248,{9});
  Emit(w,61,{4,10,7});Emit(w,61,{sampling?19u:18u,28,22});
  if(sampling) {
    if(implicit) {Emit(w,133,{4,32,10,31});Emit(w,80,{16,33,32,24});Emit(w,87,{17,29,28,33});}
    else Emit(w,88,{17,29,28,27,2,25});
  } else Emit(w,95,{17,29,28,26,2,23});
  Emit(w,81,{4,30,29,0});
  if(derivative) {Emit(w,207,{4,34,10});Emit(w,180,{5,35,34,24});Emit(w,169,{4,36,35,30,10});}
  Emit(w,186,{5,11,10,derivative?36u:30u});Emit(w,247,{13,0});Emit(w,250,{11,12,13});
  Emit(w,248,{12});Emit(w,252,{});Emit(w,248,{13});Emit(w,253,{});Emit(w,56,{});return w;
}
inline void VerifyLowered(const Words& w) {
  assert(w.size()>5 && w[0]==0x07230203u);
  uint32_t depth=0;
  unsigned modes=0,stores=0;
  for(size_t i=5;i<w.size();) {
    const auto count=w[i]>>16u,op=w[i]&65535u;
    assert(count && count<=w.size()-i);
    if(op==16 && count==3 && w[i+2]==12)++modes;
    if(op==71 && count==4 && w[i+2]==11 && w[i+3]==22)depth=w[i+1];
    if(op==62 && count>=3 && w[i+1]==depth)++stores;
    i+=count;
  }
  assert(depth && modes==1 && stores==1);
}
}
inline void TestDepth20e4Spirv() {
  using namespace hulk::eor::aot;
  using namespace depth20e4test;
  VerifyEngineSpirvSourceMetadata(hulk::eor::gpu::BuildDepth20e4ResolveSpirv());
  using hulk::eor::gpu::Depth20e4Mode;
  using hulk::eor::gpu::EffectiveDepth20e4ShaderMode;
  for(const auto mode:{Depth20e4Mode::None,Depth20e4Mode::Truncate,Depth20e4Mode::NearestEven,Depth20e4Mode::NearestEvenExplicitMSAA}) {
    assert(EffectiveDepth20e4ShaderMode(mode,false)==Depth20e4Mode::None);
    assert(EffectiveDepth20e4ShaderMode(mode,true)==mode);
  }
  for(bool explicit_depth:{false,true}) {
    const auto source=Fragment(explicit_depth);
    const auto truncate=LowerFragmentDepth20e4(source,false);
    const auto nearest=LowerFragmentDepth20e4(source,true);
    assert(truncate && nearest && *truncate!=*nearest);
    VerifyLowered(*truncate);VerifyLowered(*nearest);
    const auto msaa=LowerFragmentDepth20e4(source,true,true);
    assert(bool(msaa)==explicit_depth);
    if(msaa)assert(*msaa==*nearest); // no SampleId or changed interpolation
    assert(!LowerFragmentDepth20e4(Fragment(explicit_depth,true),true,true));
    assert(!LowerFragmentDepth20e4(Fragment(explicit_depth,true),true));
  }
  // The actual FillRect VS uses literal shuffle component 4 with Position
  // ID 4. A word-value search falsely detects a pointer escape. This
  // independent fixture has the same operand grammar, not game bytecode.
  Words shuffle{0x07230203u,0x10000u,0u,32u,0u};
  Emit(shuffle,17,{1});Emit(shuffle,14,{0,1});
  Emit(shuffle,15,{0,1,0x6e69616d,0,3,4});
  Emit(shuffle,71,{3,30,0});Emit(shuffle,71,{4,11,0});
  Emit(shuffle,19,{2});Emit(shuffle,22,{7,32});Emit(shuffle,23,{8,7,4});
  Emit(shuffle,32,{9,1,8});Emit(shuffle,32,{10,3,8});Emit(shuffle,33,{12,2});
  Emit(shuffle,59,{9,3,1});Emit(shuffle,59,{10,4,3});
  Emit(shuffle,54,{2,1,0,12});Emit(shuffle,248,{19});
  Emit(shuffle,61,{8,20,3});Emit(shuffle,79,{8,21,20,20,4,5,2,3});
  Emit(shuffle,62,{4,21});Emit(shuffle,253,{});Emit(shuffle,56,{});
  const auto shuffled=LowerVertexSampleDepth20e4(shuffle);
  assert(shuffled);
  unsigned original_shuffle=0;
  for(size_t i=5;i<shuffled->size();i+=(*shuffled)[i]>>16u)
    if(((*shuffled)[i]&65535u)==79u && (*shuffled)[i+2]==21u) {
      assert((*shuffled)[i+5]==4u && (*shuffled)[i+6]==5u);
      ++original_shuffle;
    }
  assert(original_shuffle==1u);
  auto escaped=shuffle;
  const Words read_position{0x0004003du,8u,22u,4u};
  escaped.insert(escaped.end()-2,read_position.begin(),read_position.end());
  assert(!LowerVertexSampleDepth20e4(escaped));
  assert(!SpirvInstructionMayReferenceId(Words{0x00050051u,7u,23u,20u,4u},4u));
  assert(SpirvInstructionMayReferenceId(Words{0x00050051u,7u,23u,4u,0u},4u));
  assert(!SpirvInstructionMayReferenceId(Words{0x0006000cu,7u,23u,11u,4u,20u},4u));
  assert(SpirvInstructionMayReferenceId(Words{0x0006000cu,7u,23u,11u,4u,4u},4u));
  assert(SpirvInstructionMayReferenceId(Words{0x000300f7u,4u,0u},4u));
  assert(!SpirvInstructionMayReferenceId(Words{0x000300f7u,20u,4u},4u));
  assert(SpirvInstructionMayReferenceId(Words{0x000300f9u,4u,0u},4u));
  const auto sample_vs=LowerVertexSampleDepth20e4(Vertex());
  const auto sample_ps=LowerFragmentDepth20e4(Fragment(false),true,false,true);
  assert(sample_vs && sample_ps);
  const auto varying_vs=LowerVertexSampleDepth20e4(VertexVarying());
  const auto varying_ps=LowerFragmentDepth20e4(FragmentVarying(),true,false,true);
  assert(varying_vs && varying_ps);
  VerifyLowered(*varying_ps);
  assert(LowerFragmentDepth20e4(FragmentVarying(true),true,false,true));
  assert(!LowerFragmentDepth20e4(FragmentVarying(false,true),true,false,true));
  auto conflicting=VertexVarying();
  for(size_t i=5;i<conflicting.size();i+=conflicting[i]>>16u)
    if((conflicting[i]&65535u)==71u && conflicting[i+1]==13u)conflicting[i+3]=15u;
  assert(!LowerVertexSampleDepth20e4(conflicting));
  unsigned center=0;
  for(size_t i=5;i<varying_ps->size();i+=(*varying_ps)[i]>>16u)
    if(((*varying_ps)[i]&65535u)==12u && (*varying_ps)[i+4]==78u) {
      ++center;assert((*varying_ps)[i+2]==10u);
    }
  assert(center==1u);
  for(bool sampling:{false,true}) {
    const auto texture=LowerFragmentDepth20e4(FragmentTexture(sampling),true,false,true);
    assert(texture);
    VerifyLowered(*texture);
    unsigned reads=0;
    for(size_t i=5;i<texture->size();i+=(*texture)[i]>>16u)
      if(((*texture)[i]&65535u)==(sampling?88u:95u)) {
        ++reads;assert((*texture)[i+2]==29u);
      }
    assert(reads==1u);
  }
  for(bool wide:{false,true})for(bool derivative:{false,true}) {
    const auto texture=LowerFragmentDepth20e4(FragmentTexture(true,true,false,wide,derivative),true,false,true);
    assert(texture);VerifyLowered(*texture);
    unsigned samples=0,derivatives=0;
    for(size_t i=5;i<texture->size();i+=(*texture)[i]>>16u) {
      const auto op=(*texture)[i]&65535u;
      if(op==87u) {++samples;assert((*texture)[i+2]==29u);}
      if(op==207u) {++derivatives;assert((*texture)[i+3]==10u);}
    }
    assert(samples==1u && derivatives==unsigned(derivative));
  }
  assert(!LowerFragmentDepth20e4(FragmentTexture(false,false,true),true,false,true));
  VerifyLowered(*sample_ps);
  assert(!LowerFragmentDepth20e4(Fragment(true),true,false,true));
  assert(!LowerFragmentDepth20e4(Fragment(false,true),true,false,true));
  using hulk::eor::gpu::ResolveDepth20e4ShaderMode;
  assert(ResolveDepth20e4ShaderMode(Depth20e4Mode::NearestEvenMSAA,Fragment(false))==Depth20e4Mode::NearestEvenImplicitMSAA);
  assert(ResolveDepth20e4ShaderMode(Depth20e4Mode::NearestEvenMSAA,Fragment(true))==Depth20e4Mode::NearestEvenExplicitMSAA);
  assert(!ResolveDepth20e4ShaderMode(Depth20e4Mode::NearestEvenMSAA,Words{}));
  assert(!LowerFragmentDepth20e4(Fragment(true,false,true),true));
  const auto compute_trunc=BuildDepth20e4ComputeSpirv(false);
  const auto compute_nearest=BuildDepth20e4ComputeSpirv(true);
  assert(compute_trunc!=compute_nearest && compute_trunc[3]<compute_nearest[3]);
}
