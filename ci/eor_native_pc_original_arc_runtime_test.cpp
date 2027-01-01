#include "../native_port/src/eor_native_pc_original_arc_game_runtime.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string_view>
#include <vector>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
void Check(bool condition) { if(!condition)std::abort(); }

struct TemporaryDirectory {
  std::filesystem::path path;
  TemporaryDirectory() {
    path=std::filesystem::temp_directory_path()/
        ("hulk-nativepc-original-arc-runtime-"+
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!std::filesystem::create_directories(path))
      throw std::runtime_error("Cannot create NativePC runtime test directory");
  }
  ~TemporaryDirectory() noexcept {
    std::error_code error;
    std::filesystem::remove_all(path,error);
  }
};

template<class F>
void ExpectException(F&& call) {
  bool rejected=false;
  try { call(); }
  catch(const std::exception&) { rejected=true; }
  Check(rejected);
}
}

int main() {
  using hulk::eor::world::NativeOriginalArcGameRuntime;
  TemporaryDirectory temp;

  // Complete synthetic 26-group USA index with twenty physical ARC files.
  {
    using namespace hulk::eor;
    using namespace hulk::eor::source;
    std::map<std::string,std::vector<Resource>> groups;
    for(const auto& spec:kUsaOriginalArchiveGroupSpecs){
      auto& records=groups[spec.group]; records.reserve(spec.expected_count);
      for(std::size_t i=0;i<spec.expected_count;++i)
        records.push_back(Resource{static_cast<std::uint32_t>(i+1u),static_cast<std::uint32_t>(4u+i*4u),4u,0u});
    }
    const auto root=temp.path/"full-usa-inventory";
    std::filesystem::create_directories(root);
    for(const auto& spec:kUsaOriginalArchiveGroupSpecs){
      if(!spec.expected_count)continue;
      const auto extent=static_cast<std::uint32_t>(4u+spec.expected_count*4u);
      std::vector<char> payload(extent,static_cast<char>(0x5a));
      payload[0]=static_cast<char>(extent&0xffu);
      payload[1]=static_cast<char>((extent>>8u)&0xffu);
      payload[2]=static_cast<char>((extent>>16u)&0xffu);
      payload[3]=static_cast<char>((extent>>24u)&0xffu);
      std::ofstream out(root/spec.archive_name,std::ios::binary|std::ios::trunc);
      out.write(payload.data(),static_cast<std::streamsize>(payload.size()));out.close();Check(bool(out));
    }
    const auto inventory=ResolveIndexedArchiveInventory(root,groups);
    Check(inventory.index_census_valid && inventory.complete);
    Check(inventory.indexed_group_count==26u && inventory.nonempty_group_count==20u && inventory.archives.size()==20u);
    Check(inventory.indexed_resource_count==kUsaOriginalIndexedResourceCount);
    for(const auto& spec:kUsaOriginalArchiveGroupSpecs)Check(inventory.HasArchive(spec.group)==(spec.expected_count!=0u));
    const auto quick=inventory.Read("QuickDatas",1u,4u);Check(quick.size()==4u);
    for(const auto b:quick)Check(b==std::byte{0x5a});
    Check(inventory.Read("Models",4174u,4u).size()==4u);
    Check(inventory.Read("Datasets",1114u,4u).size()==4u);
    ExpectException([&]{(void)inventory.Read("QuickDatas",999999u,4u);});
    ExpectException([&]{(void)inventory.Read("Actions",1u,4u);});
    ExpectException([&]{(void)inventory.Read("Unknown",1u,4u);});
    std::filesystem::remove(root/"QUICKDAT.ARC");
    {std::ofstream wrong(root/"QUICKDAT(3).ARC",std::ios::binary);std::array<char,32> b{};wrong.write(b.data(),b.size());}
    const auto wrong_pair=ResolveIndexedArchiveInventory(root,groups);
    Check(!wrong_pair.complete && !wrong_pair.HasArchive("QuickDatas"));
    Check(std::find(wrong_pair.missing_groups.begin(),wrong_pair.missing_groups.end(),"QuickDatas")!=wrong_pair.missing_groups.end());
    ExpectException([&]{(void)wrong_pair.Read("QuickDatas",1u,4u);});
    std::filesystem::remove(root/"QUICKDAT(3).ARC");
    {std::ofstream short_file(root/"QUICKDAT.ARC",std::ios::binary);std::array<char,4> b{};short_file.write(b.data(),b.size());}
    const auto truncated=ResolveIndexedArchiveInventory(root,groups);
    Check(!truncated.complete && !truncated.HasArchive("QuickDatas"));
    // Correct byte extent but a wrong little-endian ARC header must fail.
    {
      const auto extent=static_cast<std::uint32_t>(4u+3364u*4u);
      std::vector<char> bytes(extent,static_cast<char>(0x5a));
      const auto wrong_extent=extent-4u;
      bytes[0]=static_cast<char>(wrong_extent&0xffu);
      bytes[1]=static_cast<char>((wrong_extent>>8u)&0xffu);
      bytes[2]=static_cast<char>((wrong_extent>>16u)&0xffu);
      bytes[3]=static_cast<char>((wrong_extent>>24u)&0xffu);
      std::ofstream wrong_header(root/"QUICKDAT.ARC",std::ios::binary|std::ios::trunc);
      wrong_header.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    }
    const auto wrong_header=ResolveIndexedArchiveInventory(root,groups);
    Check(wrong_header.index_census_valid && !wrong_header.complete &&
          !wrong_header.HasArchive("QuickDatas"));
    Check(std::find(wrong_header.missing_groups.begin(),wrong_header.missing_groups.end(),
                    "QuickDatas")!=wrong_header.missing_groups.end());

    auto altered=groups;altered["QuickDatas"].pop_back();
    const auto bad_census=ResolveIndexedArchiveInventory(root,altered);
    Check(!bad_census.index_census_valid && !bad_census.complete);
    ExpectException([&]{(void)bad_census.Read("Models",1u,4u);});

    // Restore the valid archive header so the next assertion isolates
    // overlap rejection rather than inheriting the prior header failure.
    {
      const auto extent=static_cast<std::uint32_t>(4u+3364u*4u);
      std::vector<char> bytes(extent,static_cast<char>(0x5a));
      bytes[0]=static_cast<char>(extent&0xffu);
      bytes[1]=static_cast<char>((extent>>8u)&0xffu);
      bytes[2]=static_cast<char>((extent>>16u)&0xffu);
      bytes[3]=static_cast<char>((extent>>24u)&0xffu);
      std::ofstream valid_header(root/"QUICKDAT.ARC",std::ios::binary|std::ios::trunc);
      valid_header.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    }
    auto overlapped=groups;
    overlapped["QuickDatas"][1].offset=overlapped["QuickDatas"][0].offset;
    const auto bad_ranges=ResolveIndexedArchiveInventory(root,overlapped);
    Check(bad_ranges.index_census_valid && !bad_ranges.complete &&
          !bad_ranges.HasArchive("QuickDatas"));
  }
  // A missing root cannot select a default path or proceed to Vulkan startup.
  ExpectException([] { NativeOriginalArcGameRuntime runtime({},nullptr,nullptr); });

  // Reject a non-directory before touching Diligent or creating a worker.
  const auto regular_file=temp.path/"not-a-game-root.bin";
  { std::ofstream out(regular_file,std::ios::binary); out<<"not a game directory"; }
  ExpectException([&] { NativeOriginalArcGameRuntime runtime(regular_file,nullptr,nullptr); });

  // Texture-view admission has two different source-proof forms:
  // mip-layout proofs for 2D/array/1D and one standalone inline proof for cube.
  hulk::eor::textures::OriginalTexture texture{};
  texture.hash=0x13572468u;
  texture.source_record.hash=texture.hash;
  texture.pinned_usa_index=true;
  texture.original_mip_plan.emplace();
  texture.original_mip_plan->absolute_source_offsets_proven=true;
  texture.verified_gpu_mips.emplace();
  using Color=hulk::eor::gpu::OriginalTextureColorSpace;
  using View=hulk::eor::gpu::OriginalTextureViewKind;
  Check(hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::Linear,View::Native2D));
  Check(hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::SRGB,View::NativeX2DArray));
  Check(hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::Linear,View::Native1D));
  Check(!hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::Unknown,View::Native2D));
  Check(!hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::Linear,View::NativeCube));
  texture.verified_cube.emplace();
  texture.original_inline_section.emplace();
  texture.verified_gpu_mips.reset();
  texture.original_mip_plan.reset();
  Check(hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::Linear,View::NativeCube));
  Check(!hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::SRGB,View::NativeCube));
  texture.original_stream.emplace();
  Check(!hulk::eor::gpu::IsVerifiedOriginalArchiveTextureRequest(
      texture,Color::Linear,View::NativeCube));

  // The hash-domain predicate accepts only an indexed, non-zero record.
  const std::array<hulk::eor::Resource,3> indexed{{
      {0x10203040u,0u,16u,0u},
      {0x50607080u,16u,32u,0u},
      {0x90abcdefu,48u,64u,0u}}};
  Check(hulk::eor::world::IsIndexedOriginalModelHash(indexed,0x10203040u));
  Check(hulk::eor::world::IsIndexedOriginalModelHash(indexed,0x90abcdefu));
  Check(!hulk::eor::world::IsIndexedOriginalModelHash(indexed,0u));
  Check(!hulk::eor::world::IsIndexedOriginalModelHash(indexed,0xdeadbeefu));
  Check(!hulk::eor::world::IsIndexedOriginalModelHash({},0x10203040u));

  // A directory without one coherent, pinned-USA four-file family is not
  // treated as partial assets, HPK fallback or a guessed retail PC install.
  const auto empty_root=temp.path/"empty-game";
  std::filesystem::create_directories(empty_root);
  bool precise_failure=false;
  try { NativeOriginalArcGameRuntime runtime(empty_root,nullptr,nullptr); }
  catch(const std::runtime_error& error) {
    precise_failure=std::string(error.what()).find(
        "No complete original USA INDEX.IND/MODELS.ARC/TEXTURES.ARC/TEXSTREAMS.ARC family")!=std::string::npos;
  }
  Check(precise_failure);
  return 0;
}
