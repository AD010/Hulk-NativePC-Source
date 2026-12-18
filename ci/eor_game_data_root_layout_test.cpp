#include "../native_port/src/native_game_data_root_layout.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace fs=std::filesystem;

static void WriteIndex(const fs::path& path,const char* identity) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path,std::ios::binary|std::ios::trunc);
  assert(out);
  out<<identity;
  assert(out.good());
}
static bool VerifyUsa(const fs::path& path) {
  std::ifstream in(path,std::ios::binary);
  std::string identity;
  in>>identity;
  return !in.fail() && identity=="PINNED-USA";
}
int main() {
  std::error_code ec;
  const auto root=fs::temp_directory_path()/"hulk-nativepc-data-root-layout-test";
  fs::remove_all(root,ec);
  fs::create_directories(root,ec);
  assert(!ec);
  const auto cleanup=[&]{std::error_code ignored;fs::remove_all(root,ignored);};

  // Original PC-style layout: users may select either GameRoot or Data.
  const auto pc=root/"pc";
  WriteIndex(pc/"Data"/"INDEX.IND","PINNED-USA");
  assert(hulk::assets::layout::NormalizeGameRoot(pc,VerifyUsa)==pc);
  assert(hulk::assets::layout::NormalizeGameRoot(pc/"Data",VerifyUsa)==pc);
  assert(hulk::assets::layout::NormalizeGameRoot(pc/"Data"/"INDEX.IND",VerifyUsa)==pc);

  // A directly selected resource folder with the global index at its root.
  const auto direct=root/"direct-data";
  WriteIndex(direct/"INDEX.IND","PINNED-USA");
  assert(hulk::assets::layout::NormalizeGameRoot(direct,VerifyUsa)==direct);
  assert(hulk::assets::layout::NormalizeGameRoot(direct/"INDEX.IND",VerifyUsa)==direct);

  // Original extracted USA directory layout still resolves to installation root.
  const auto legacy=root/"legacy";
  WriteIndex(legacy/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND","PINNED-USA");
  assert(hulk::assets::layout::NormalizeGameRoot(
      legacy/"DATA"/"XENON"/"USENGLISH",VerifyUsa)==legacy);
  assert(hulk::assets::layout::NormalizeGameRoot(
      legacy/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND",VerifyUsa)==legacy);

  // A regional/wrong index must not be accepted merely because its filename matches.
  const auto wrong=root/"wrong-region";
  WriteIndex(wrong/"Data"/"INDEX.IND","PAL-INDEX");
  assert(!hulk::assets::layout::ContainsPinnedUsaIndex(wrong,VerifyUsa));
  assert(hulk::assets::layout::NormalizeGameRoot(wrong/"Data",VerifyUsa)==wrong/"Data");

  cleanup();
}
