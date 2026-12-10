#include "../native_port/src/eor_original_virtual_shader_identity.h"
#include "eor_exact_shader_digest_test.h"
#include <array>
#include <cassert>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <vector>

using namespace hulk::eor::aot;
void Le32(std::vector<uint8_t>& out,uint32_t value) {
  for(unsigned i=0;i<4;++i)out.push_back(uint8_t(value>>(8*i)));
}
std::array<uint8_t,36> SourceHeader(Stage stage) {
  std::array<uint8_t,36> out{};
  out[0]=0x10;out[1]=0x2a;out[2]=0x11;
  out[3]=stage==Stage::Vertex?1u:0u;
  out[7]=36; // Original ShaderContainer virtual byte size BE32
  out[11]=4; // Source physical microcode bytes (not part of this digest)
  return out;
}
std::vector<uint8_t> PrivateIndex() {
  std::vector<uint8_t> out{'H','E','O','R','V','R','T','1'};
  Le32(out,2);Le32(out,1);
  for(const auto stage:{Stage::Vertex,Stage::Pixel}) {
    const auto header=SourceHeader(stage);
    const auto digest=OriginalShaderVirtualSha256(header);
    out.insert(out.end(),digest.begin(),digest.end());
    out.insert(out.end(),32,stage==Stage::Vertex?0x11u:0x22u);
    Le32(out,static_cast<uint32_t>(stage));
    Le32(out,36u);
  }
  return out;
}
void Write(const std::filesystem::path& p,const std::vector<uint8_t>& blob) {
  std::ofstream stream(p,std::ios::binary|std::ios::trunc);
  stream.write(reinterpret_cast<const char*>(blob.data()),
               static_cast<std::streamsize>(blob.size()));
}
void Reject(const std::function<void()>& run) {
  bool failed=false;
  try {run();}
  catch(const std::invalid_argument&) {failed=true;}
  assert(failed);
}
int main() {
  TestExactShaderDigest();
  const std::array<uint8_t,3> abc{'a','b','c'};
  constexpr Digest abc_sha{
      0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,
      0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
      0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,
      0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
  assert(OriginalShaderVirtualSha256(abc)==abc_sha);
  // Synthetic layout matching the source-authenticated UPDB record.
  // The filename alone can change; any other byte changes the key.
  std::vector<uint8_t> debug(96);
  auto word=[&](size_t at,uint32_t value) {
    for(unsigned i=0;i<4;++i)debug[at+i]=uint8_t(value>>(24-8*i));
  };
  word(0,0x102a1100);word(4,96);word(8,36);
  word(12,36);word(16,52);word(40,8);
  const std::string filename="abc.updb";
  std::copy(filename.begin(),filename.end(),debug.begin()+44);
  const auto debug_key=OriginalPixelDebugHeaderKey(debug);
  assert(debug_key);
  debug[44]='z';assert(OriginalPixelDebugHeaderKey(debug)==debug_key);
  std::fill(debug.begin()+44,debug.begin()+52,uint8_t{0});
  assert(OriginalPixelDebugHeaderKey(debug)==debug_key);
  debug[75]=1;assert(OriginalPixelDebugHeaderKey(debug)!=debug_key);
  debug[75]=0;word(16,51);assert(!OriginalPixelDebugHeaderKey(debug));
  word(16,52);word(20,56);word(24,72);
  const auto metadata_key=OriginalPixelMetadataKey(debug);
  assert(metadata_key);
  auto stripped=debug;
  stripped.erase(stripped.begin()+36,stripped.begin()+52);
  auto strip_word=[&](size_t at,uint32_t value) {
    for(unsigned i=0;i<4;++i)stripped[at+i]=uint8_t(value>>(24-8*i));
  };
  strip_word(4,static_cast<uint32_t>(stripped.size()));strip_word(12,0);
  strip_word(16,36);strip_word(20,40);strip_word(24,56);
  assert(OriginalPixelMetadataKey(stripped)==metadata_key);
  stripped[68]=1;assert(OriginalPixelMetadataKey(stripped)!=metadata_key);
  stripped[68]=0;strip_word(28,1);assert(!OriginalPixelMetadataKey(stripped));
  // The same source directory must be independently accepted for VS,
  // while stage identity and all executable metadata remain significant.
  strip_word(28,0);stripped[3]=1;debug[3]=1;
  const auto vertex_debug=OriginalVertexDebugHeaderKey(debug);
  const auto vertex_meta=OriginalVertexMetadataKey(debug);
  assert(vertex_debug && vertex_meta && *vertex_debug!=*debug_key);
  assert(OriginalVertexMetadataKey(stripped)==vertex_meta);
  assert(!OriginalPixelDebugHeaderKey(debug) && !OriginalPixelMetadataKey(stripped));
  stripped[68]=1;assert(OriginalVertexMetadataKey(stripped)!=vertex_meta);
  stripped[68]=0;debug[3]=0;stripped[3]=0;
  // Repeated normalized lookup must never carry the previous stage or
  // a changed executable metadata byte across a cache hit.
  const auto stable_debug=OriginalPixelDebugHeaderKey(debug);
  const auto stable_meta=OriginalPixelMetadataKey(stripped);
  assert(stable_debug && stable_meta);
  for(unsigned repeat=0;repeat<1024;++repeat) {
    assert(OriginalPixelDebugHeaderKey(debug)==stable_debug);
    assert(OriginalPixelMetadataKey(stripped)==stable_meta);
    assert(!OriginalVertexDebugHeaderKey(debug));
    assert(!OriginalVertexMetadataKey(stripped));
    auto edited=stripped;
    edited[68]=static_cast<uint8_t>(repeat%255u+1u);
    assert(OriginalPixelMetadataKey(edited)!=stable_meta);
    auto invalid=debug;
    invalid[43]=0xffu;
    assert(!OriginalPixelDebugHeaderKey(invalid));
  }
  // Independent Python hashlib reference SHA256 for a 36-byte Xenos
  // virtual stage header; no source program was embedded in the test.
  const auto vs=SourceHeader(Stage::Vertex),ps=SourceHeader(Stage::Pixel);
  const Digest vs_hash{
      0xfd,0x4d,0xc1,0x43,0xd3,0x7a,0x6c,0xbc,
      0x31,0x89,0x24,0x79,0x3a,0x82,0x84,0x1c,
      0xe6,0x55,0x7b,0x3b,0xd8,0x66,0x36,0x77,
      0xa9,0x11,0x7d,0x3f,0xad,0x7d,0x2d,0x3d};
  assert(OriginalShaderVirtualSha256(vs)==vs_hash);
  const auto p=std::filesystem::temp_directory_path()/
      "hulk-original-virtual-shader-synthetic.bin";
  auto blob=PrivateIndex();
  Write(p,blob);
  OriginalVirtualShaderIdentity bank;bank.Load(p);
  assert(bank.size()==2);
  OriginalVirtualShaderIdentity same_bank;same_bank.Load(p);
  assert(&same_bank!=&bank &&
         bank.SameOriginalSources(same_bank) &&
         same_bank.SameOriginalSources(bank));
  // Matching record counts alone cannot authorize a new shader generation.
  // Change the original full source SHA without changing its stage, length
  // or virtual hash: a separate loaded index must be rejected as different.
  auto modified_bank=blob;
  modified_bank[16+32]^=0x01u;
  Write(p,modified_bank);
  OriginalVirtualShaderIdentity divergent;divergent.Load(p);
  assert(divergent.size()==bank.size() &&
         !bank.SameOriginalSources(divergent));
  Write(p,blob);
  auto vertex=bank.FindOriginalSource(vs,Stage::Vertex);
  auto pixel=bank.FindOriginalSource(ps,Stage::Pixel);
  assert(vertex && (*vertex)[0]==0x11u);
  assert(pixel && (*pixel)[0]==0x22u);
  assert(!bank.FindOriginalSource(vs,Stage::Pixel));
  assert(!bank.FindOriginalSource(ps,Stage::Vertex));
  // Repeated Draws can reuse the digest, but a new bank must still resolve
  // the same exact bytes against its own authenticated mapping.
  for(unsigned repeat=0;repeat<1024;++repeat) {
    assert(bank.FindOriginalSource(vs,Stage::Vertex)==vertex);
    assert(bank.FindOriginalSource(ps,Stage::Pixel)==pixel);
    const auto other=divergent.FindOriginalSource(vs,Stage::Vertex);
    const auto other_ps=divergent.FindOriginalSource(ps,Stage::Pixel);
    assert(other && other_ps && (*other!=*vertex || *other_ps!=*pixel));
    auto edited=ps;
    edited[30]=static_cast<uint8_t>(repeat%255u+1u);
    assert(!bank.FindOriginalSource(edited,Stage::Pixel));
  }
  auto corrupt=vs;
  corrupt[34]=0x55;
  assert(!bank.FindOriginalSource(corrupt,Stage::Vertex));
  corrupt=vs;corrupt[7]=35;
  assert(!bank.FindOriginalSource(corrupt,Stage::Vertex));
  assert(!bank.FindOriginalSource(
      std::span<const uint8_t>(vs.data(),35),Stage::Vertex));
  // Runtime proof must match the SAME live XDK object, authentic guest
  // header, stage AND original full source SHA. No class-name shortcut.
  OriginalLiveXdkShaderHeaderWitness live{
      0x81234000u,0x81234368u,true,
      std::vector<uint8_t>(vs.begin(),vs.end()),17u,3u};
  Digest expected_vertex{};expected_vertex.fill(0x11u);
  Digest expected_pixel{};expected_pixel.fill(0x22u);
  assert(MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_vertex,17u,3u));
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234004u,Stage::Vertex,expected_vertex,17u,3u));
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Pixel,expected_pixel,17u,3u));
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_pixel,17u,3u));
  // Reused object at another frame or ordinal cannot borrow a stale SHA.
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_vertex,18u,3u));
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_vertex,17u,4u));
  live.original_object_to_header_abi_verified=false;
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_vertex,17u,3u));
  live.original_object_to_header_abi_verified=true;
  live.original_virtual_header_guest_address=0x8123436Cu;
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_vertex,17u,3u));
  live.original_virtual_header_guest_address=0x81234368u;
  live.exact_original_guest_virtual_header[34]^=0x55u;
  assert(!MatchesOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,expected_vertex,17u,3u));
  // Source digests are recovered from live VS/PS header bytes and their
  // original guest-object identities, then mapped back to the unique
  // ShaderEffects effect/pass without trusting an asserted class name.
  live.exact_original_guest_virtual_header.assign(vs.begin(),vs.end());
  const auto resolved_vs=ResolveOriginalLiveXdkShaderSource(
      bank,live,0x81234000u,Stage::Vertex,17u,3u);
  assert(resolved_vs && *resolved_vs==expected_vertex);
  OriginalLiveXdkShaderHeaderWitness pixel_live{
      0x81235000u,0x81235028u,true,
      std::vector<uint8_t>(ps.begin(),ps.end()),17u,3u};
  const auto resolved_ps=ResolveOriginalLiveXdkShaderSource(
      bank,pixel_live,0x81235000u,Stage::Pixel,17u,3u);
  assert(resolved_ps && *resolved_ps==expected_pixel);
  std::vector<uint8_t> effect_blob{'H','E','O','R','M','A','T','2'};
  Le32(effect_blob,1u);Le32(effect_blob,2u);
  Le32(effect_blob,0x1234u);Le32(effect_blob,0u);
  effect_blob.insert(effect_blob.end(),expected_vertex.begin(),expected_vertex.end());
  effect_blob.insert(effect_blob.end(),expected_pixel.begin(),expected_pixel.end());
  const auto effect_file=std::filesystem::temp_directory_path()/
      "hulk-original-live-shader-effect-synthetic.bin";
  Write(effect_file,effect_blob);
  EffectCatalog effects;effects.Load(effect_file);
  assert(effects.UniqueVertexForPixel(expected_pixel)==expected_vertex);
  assert(!effects.UniqueVertexForPixel(Digest{}));
  // A paired field without original physical program bytes cannot
  // authorize a forged or circular original vertex identity.
  auto forged_vertex=live;
  forged_vertex.alias_paired_vertex_source=expected_vertex;
  assert(!ResolveOriginalLiveEorEffectPass(bank,effects,forged_vertex,pixel_live,
      0x81234000u,0x81235000u,17u,3u));
  auto live_pass=ResolveOriginalLiveEorEffectPass(
      bank,effects,live,pixel_live,0x81234000u,0x81235000u,17u,3u);
  assert(live_pass && live_pass->effect_hash==0x1234u &&
         live_pass->pass_index==0u);
  assert(!ResolveOriginalLiveEorEffectPass(
      bank,effects,live,pixel_live,0x81234000u,0x81235004u,17u,3u));
  assert(!ResolveOriginalLiveEorEffectPass(
      bank,effects,live,pixel_live,0x81234000u,0x81235000u,17u,4u));
  auto wrong_pixel=pixel_live;
  wrong_pixel.exact_original_guest_virtual_header[25]^=0x40u;
  assert(!ResolveOriginalLiveEorEffectPass(
      bank,effects,live,wrong_pixel,0x81234000u,0x81235000u,17u,3u));
  std::filesystem::remove(effect_file);
  std::vector<uint8_t> guest(0x4000u);
  const auto read_guest=[](void* user, uint32_t where, std::byte* output,
                           size_t length) -> bool {
    const auto& bytes=*static_cast<const std::vector<uint8_t>*>(user);
    if (uint64_t(where)+length>bytes.size()) return false;
    std::memcpy(output,bytes.data()+where,length);
    return true;
  };
  constexpr uint32_t bound_vs=0x1000, bound_ps=0x2000;
  const auto capture=[&](uint32_t object, Stage stage) {
    return ObserveOriginalBoundXdkShader(bank,object,stage,read_guest,&guest,17,3);
  };
  std::copy(vs.begin(),vs.end(),guest.begin()+bound_vs+872);
  std::copy(ps.begin(),ps.end(),guest.begin()+bound_ps+40);
  auto vs_at_draw=capture(bound_vs,Stage::Vertex);
  auto ps_at_draw=capture(bound_ps,Stage::Pixel);
  assert(vs_at_draw && ps_at_draw);
  assert(vs_at_draw->original_virtual_header_guest_address==bound_vs+872);
  assert(ps_at_draw->original_virtual_header_guest_address==bound_ps+40);
  assert(MatchesOriginalLiveXdkShaderSource(
      bank,*vs_at_draw,bound_vs,Stage::Vertex,expected_vertex,17,3));
  assert(MatchesOriginalLiveXdkShaderSource(
      bank,*ps_at_draw,bound_ps,Stage::Pixel,expected_pixel,17,3));
  assert(!capture(bound_vs,Stage::Pixel));
  assert(!capture(bound_vs+4,Stage::Vertex));
  assert(!capture(UINT32_MAX-7,Stage::Vertex));
  assert(!capture(0,Stage::Pixel));
  guest[bound_vs+872+25]^=0x20;
  assert(!capture(bound_vs,Stage::Vertex));
  guest[bound_ps+40+4]=1; // oversized or truncated virtual part
  assert(!capture(bound_ps,Stage::Pixel));
  // Two TFETCH instructions reached through the same EXEC clause: slot 0
  // inherits the shadow, slot 3 explicitly requests point filtering.
  std::vector<uint8_t> program(96);
  auto put=[](auto& data,size_t offset,uint32_t value) {
    for(unsigned i=0;i<4;++i)data[offset+i]=uint8_t(value>>(24-8*i));
  };
  put(program,0,0x102a1100);put(program,4,60);put(program,8,36);
  put(program,24,36);put(program,40,36);
  put(program,60,1|(2u<<12)|(5u<<16));put(program,64,2u<<12);
  put(program,72,1);put(program,76,(63u<<12)|(7u<<18)|(1u<<28));put(program,80,1u<<14);
  put(program,84,1|(3u<<20));put(program,88,7u<<18);
  const auto source=SourceSha256(program);
  const auto policy=ReadOriginalPixelSamplerControls(program,source);
  assert(policy && policy->source==source && policy->sampled_slots==9 && policy->point_slots==8 && policy->implicit_2d_slots==1);
  for(const auto& [offset,bit]:std::array<std::pair<size_t,uint32_t>,7>{{
      {76,1u<<28},{76,1u<<29},{80,1u},{80,2u},{80,1u<<14},{80,1u<<16},{80,1u<<30}}}) {
    auto unsafe=program;
    const auto* b=unsafe.data()+offset;
    put(unsafe,offset,(uint32_t(b[0])<<24|uint32_t(b[1])<<16|uint32_t(b[2])<<8|b[3])^bit);
    const auto decoded=ReadOriginalPixelSamplerControls(unsafe,SourceSha256(unsafe));
    assert(decoded && !decoded->implicit_2d_slots);
  }
  auto helper=program;put(helper,84,25u);
  const auto no_gradient=ReadOriginalPixelSamplerControls(helper,SourceSha256(helper));
  assert(no_gradient && !no_gradient->implicit_2d_slots);
  assert(!ReadOriginalPixelSamplerControls(program,expected_pixel));
  auto bad=program;
  put(bad,84,1); // Two incompatible filters for the same slot.
  assert(!ReadOriginalPixelSamplerControls(bad,SourceSha256(bad)));
  put(bad,40,48); // EXEC payload outside the container.
  assert(!ReadOriginalPixelSamplerControls(bad,SourceSha256(bad)));
  constexpr uint32_t code_address=0x3000;
  put(guest,bound_ps+24,code_address);
  std::copy(program.begin()+60,program.end(),guest.begin()+code_address);
  auto witness=*ps_at_draw;
  witness.exact_original_guest_virtual_header.assign(program.begin(),program.begin()+60);
  OriginalPixelSamplerCache cache;
  auto sampling=[&] {
    return CaptureOriginalPixelSamplerControls(witness,source,read_guest,&guest,cache);
  };
  assert(sampling() && sampling()->point_slots==8 && cache.size()==1);
  guest[code_address+32]^=1;
  assert(!sampling()); // Same virtual header and pointer with rewritten physical bytes.
  guest[code_address+32]^=1;
  witness.exact_original_guest_virtual_header[20]^=1;
  assert(!sampling());
  witness.exact_original_guest_virtual_header[20]^=1;
  put(guest,bound_ps+24,UINT32_MAX-8);
  assert(!sampling());
  put(guest,bound_ps+24,code_address);
  assert(sampling());
  // A cached program needs just the live pointer read and one exact
  // comparison. Reject changes, inaccessible code, and changed metadata.
  const auto pointer_only=[](void* user,uint32_t where,std::byte* out,size_t n)->bool {
    if(n!=4u || where!=0x2000u+24u)return false;
    const auto& bytes=*static_cast<const std::vector<uint8_t>*>(user);
    std::memcpy(out,bytes.data()+where,n);return true;
  };
  const auto compare=[](void* user,uint32_t where,const std::byte* expected,size_t n) noexcept -> std::optional<bool> {
    const auto& bytes=*static_cast<const std::vector<uint8_t>*>(user);
    if(uint64_t(where)+n>bytes.size())return {};
    return std::memcmp(bytes.data()+where,expected,n)==0;
  };
  auto fast=[&] {
    return CaptureOriginalPixelSamplerControls(witness,source,pointer_only,&guest,cache,nullptr,compare);
  };
  assert(fast() && fast()->point_slots==8u);
  guest[code_address+35]^=1u;assert(!fast());
  guest[code_address+35]^=1u;
  put(guest,bound_ps+24,0x4000u);assert(!fast());
  put(guest,bound_ps+24,code_address);assert(fast());
  auto original=blob;
  blob[0]='X';Write(p,blob);
  Reject([&] {bank.Load(p);}); assert(bank.size()==2);
  blob=original;blob.pop_back();Write(p,blob);
  Reject([&] {bank.Load(p);});
  blob=original;
  // Second virtual hash and first hash duplicate -> ambiguous source owner.
  for(size_t i=0;i<32;++i)blob[16+72+i]=blob[16+i];
  Write(p,blob);Reject([&] {bank.Load(p);});
  blob=original;
  // Different virtual identity cannot point to same original full SHA.
  for(size_t i=0;i<32;++i)blob[16+72+32+i]=blob[16+32+i];
  Write(p,blob);Reject([&] {bank.Load(p);});
  blob=original;
  blob[16+64]=3; // unknown original stage
  Write(p,blob);Reject([&] {bank.Load(p);});
  assert(bank.FindOriginalSource(vs,Stage::Vertex));
  bank.Clear();assert(bank.size()==0 &&
                      !bank.FindOriginalSource(vs,Stage::Vertex));
  std::filesystem::remove(p);
}
