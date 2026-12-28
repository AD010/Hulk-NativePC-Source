#include "../native_port/src/eor_native_pc_original_arc_game_runtime.h"

#include <array>
#include <chrono>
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

  // A missing root cannot select a default path or proceed to Vulkan startup.
  ExpectException([] { NativeOriginalArcGameRuntime runtime({},nullptr,nullptr); });

  TemporaryDirectory temp;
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
