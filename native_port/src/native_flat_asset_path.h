#pragma once
#include <string>
#include <string_view>
#include <optional>

namespace hulk::assets {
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
