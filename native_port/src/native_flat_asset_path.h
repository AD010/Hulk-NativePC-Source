#pragma once
#include <string>
#include <string_view>
#include <optional>
#include <array>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace hulk::assets {
// Only the four original opening CRI movies, never arbitrary guest
// paths or localized cutscenes. Preserve the exact filename and require
// an unambiguous, real CRID file inside the selected game root.
// The normal original path is resolved FIRST by the file device.
inline std::optional<std::string> IntroMovieName(std::string_view path) {
  if(!path.empty() && (path.front()=='\\' || path.front()=='/'))path.remove_prefix(1);
  std::string normalized(path);
  for(auto& c:normalized){
    if(c=='/')c='\\';
    else if(c>='a' && c<='z')c=static_cast<char>(c-'a'+'A');
  }
  constexpr std::string_view prefix="DATA\\XENON\\MOVIES\\";
  if(!normalized.starts_with(prefix))return {};
  auto name=normalized.substr(prefix.size());
  if(name!="SEGA.USM" && name!="EOR.USM" && name!="MARVEL.USM" && name!="CRI.USM")return {};
  return name;
}
inline bool IsOriginalCriMovie(const std::filesystem::path& path) noexcept {
  try {
    std::error_code ec;
    if(!std::filesystem::is_regular_file(path,ec) || ec ||
       std::filesystem::file_size(path,ec)<32u || ec)return false;
    std::ifstream in(path,std::ios::binary);
    std::array<char,4> magic{};
    return bool(in.read(magic.data(),4)) && magic==std::array<char,4>{'C','R','I','D'};
  }catch(...){return false;}
}
inline std::optional<std::string> FindOriginalIntroMovieAlias(
    const std::filesystem::path& root,std::string_view request) {
  const auto name=IntroMovieName(request);
  if(root.empty() || !name)return {};
  // These are only alternate physical layouts of the selected game.
  // No network lookup, new file generation or substitution of contents.
  constexpr std::array<std::string_view,5> dirs{
      "MOVIES","DATA/MOVIES","XENON/MOVIES","ASSETS/MOVIES","DATA/XENON/USENGLISH/MOVIES"};
  std::optional<std::string> found;
  std::filesystem::path physical;
  for(auto dir:dirs) {
    const auto relative=std::filesystem::path(dir)/ *name;
    const auto candidate=root/relative;
    if(!IsOriginalCriMovie(candidate))continue;
    // Reject junctions/symlinks escaping the owner-selected game root.
    std::error_code ec;
    const auto canonical=std::filesystem::weakly_canonical(candidate,ec);
    if(ec)continue;
    const auto root_path=std::filesystem::weakly_canonical(root,ec);
    if(ec)continue;
    const auto below=canonical.lexically_relative(root_path);
    if(below.empty() || below.is_absolute() || *below.begin()=="..")continue;
    if(found) {
      if(std::filesystem::equivalent(physical,candidate,ec) && !ec)continue;
      return {}; // different valid files: refuse guessing
    }
    physical=candidate;
    found=std::string(dir)+"/"+*name;
    for(auto& ch:*found)if(ch=='/')ch='\\';
  }
  return found;
}
// Translate only the old game data prefix, not arbitrary disk paths.
// Returned path remains relative to the existing read-only game root.
inline std::optional<std::string> FlatAssetPath(std::string_view path,
                                               std::string_view layout) {
  if(layout!="Data" && layout!="Assets")return {};
  if(!path.empty() && (path.front()=='\\' || path.front()=='/'))path.remove_prefix(1);
  const auto next=[](std::string_view& s) {
    auto end=s.find_first_of("/\\");
    auto part=s.substr(0,end);
    if(end==std::string_view::npos)s={};else s.remove_prefix(end+1);
    return part;
  };
  const auto equals=[](std::string_view a,std::string_view b) {
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i) {
      auto ch=a[i];if(ch>='a' && ch<='z')ch=char(ch-'a'+'A');
      if(ch!=b[i])return false;
    }
    return true;
  };
  if(!equals(next(path),"DATA") || !equals(next(path),"XENON"))return {};
  std::string result(layout);
  while(!path.empty()) {
    const auto part=next(path);
    if(part.empty() || part=="." || part==".." ||
       part.find_first_of(":")!=std::string_view::npos ||
       part.find('\0')!=std::string_view::npos)return {};
    result+='\\';result.append(part);
  }
  return result;
}
}
