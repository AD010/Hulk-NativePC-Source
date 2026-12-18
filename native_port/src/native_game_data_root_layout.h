#pragma once
// Normalize both historical NativePC roots (game root and direct Data folder)
// without trusting a filename or a regional index. The caller supplies the
// cryptographic identity check for each candidate INDEX.IND.
#include <array>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace hulk::assets::layout {
inline bool IsIndexFilename(const std::filesystem::path& path) noexcept {
  const auto name=path.filename().string();
  constexpr std::string_view expected="INDEX.IND";
  if(name.size()!=expected.size())return false;
  for(std::size_t i=0;i<name.size();++i) {
    char c=name[i];
    if(c>='a' && c<='z')c=static_cast<char>(c-'a'+'A');
    if(c!=expected[i])return false;
  }
  return true;
}
inline bool IsRegularFile(const std::filesystem::path& path) noexcept {
  std::error_code ec;
  return std::filesystem::is_regular_file(path,ec) && !ec;
}

// Candidate paths cover the old PC-style Data/Assets layouts, a data
// directory selected directly by the user, and the original extracted
// DATA/XENON layouts. All paths remain under the selected installation.
inline std::array<std::filesystem::path,15> UsaIndexCandidates(
    const std::filesystem::path& root) {
  return {
    root/"INDEX.IND",
    root/"Data"/"INDEX.IND",
    root/"Assets"/"INDEX.IND",
    root/"DATA"/"INDEX.IND",
    root/"DATA"/"XENON"/"INDEX.IND",
    root/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND",
    root/"DATA"/"XENON"/"UKENGLISH"/"INDEX.IND",
    root/"Data"/"Xenon"/"INDEX.IND",
    root/"Data"/"Xenon"/"USENGLISH"/"INDEX.IND",
    root/"Data"/"Xenon"/"UKENGLISH"/"INDEX.IND",
    root/"XENON"/"INDEX.IND",
    root/"XENON"/"USENGLISH"/"INDEX.IND",
    root/"XENON"/"UKENGLISH"/"INDEX.IND",
    root/"USENGLISH"/"INDEX.IND",
    root/"UKENGLISH"/"INDEX.IND"
  };
}

template<class Verify>
bool ContainsPinnedUsaIndex(const std::filesystem::path& root,Verify&& verify) {
  if(root.empty())return false;
  for(const auto& index:UsaIndexCandidates(root)) {
    if(!IsRegularFile(index))continue;
    try {
      if(verify(index))return true;
    } catch(...) {}
  }
  return false;
}

// Return the highest nearby directory that still contains the same verified
// USA index. Thus GameRoot, GameRoot\Data, GameRoot\Data\INDEX.IND and the
// old GameRoot\DATA\XENON\USENGLISH selection all resolve consistently to
// GameRoot. A missing or wrong-region index is never promoted to a valid root.
// Probe the launch working directory before executable-relative fallbacks.
// This covers shortcuts whose "Start in" directory is the original PC game
// root, while preserving the historical .\\game and parent\\game layouts.
inline std::array<std::filesystem::path,8> GameRootCandidates(
    const std::filesystem::path& executable_dir,
    const std::filesystem::path& working_dir) {
  return {
    working_dir/"game", working_dir,
    working_dir.parent_path()/"game", working_dir.parent_path(),
    executable_dir/"game", executable_dir,
    executable_dir.parent_path()/"game", executable_dir.parent_path()
  };
}

template<class Verify>
std::filesystem::path NormalizeGameRoot(std::filesystem::path selected,
                                        Verify&& verify) {
  if(selected.empty())return selected;
  const auto fallback=IsIndexFilename(selected)?selected.parent_path():selected;
  if(fallback.empty())return selected;
  auto current=fallback;
  auto best=std::filesystem::path{};
  for(unsigned depth=0;depth<6 && !current.empty();++depth) {
    if(ContainsPinnedUsaIndex(current,verify))best=current;
    const auto parent=current.parent_path();
    if(parent==current)break;
    current=parent;
  }
  return best.empty()?fallback:best;
}
} // namespace hulk::assets::layout
