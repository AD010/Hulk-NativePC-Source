#pragma once
#include "eor_archive.h"
#include <algorithm>
#include <optional>
#include <exception>
#include <array>
#include <filesystem>
#include <vector>
#include <utility>

namespace hulk::eor::source {
struct OriginalArchiveLocation {
  std::filesystem::path index, directory;
  bool operator==(const OriginalArchiveLocation&) const = default;
};
inline bool IsArchiveFile(const std::filesystem::path& file) {
  std::error_code error;
  return std::filesystem::is_regular_file(file,error) && !error;
}
// The native host can read a PC-style Data directory without a XENON
// mount. These are path candidates only: the existing pinned index and
// archive readers remain the authority for the actual resource format.
inline std::vector<OriginalArchiveLocation> OriginalArchiveLocations(const std::filesystem::path& root) {
  if(root.empty())return {};
  std::vector<OriginalArchiveLocation> result;
  const auto add=[&](const std::filesystem::path& index,const std::filesystem::path& dir){
    if(!IsArchiveFile(index))return;
    OriginalArchiveLocation value{index,dir};
    if(std::find(result.begin(),result.end(),value)==result.end())result.push_back(std::move(value));
  };
  const auto family=[&](const std::filesystem::path& base){
    const std::array dirs{base,base/"USENGLISH",base/"UKENGLISH"};
    for(const auto& dir:dirs)for(auto name:{"INDEX.IND","indexXBOX360.ind","index(1).ind","index(2).ind","index(3).ind"}) {
      add(dir/name,dir);
      if(dir!=base)add(dir/name,base);
      else {add(dir/name,base/"USENGLISH");add(dir/name,base/"UKENGLISH");}
    }
  };
  // Prefer a self-contained PC-style pack. Never pair its index with a
  // different native family merely because a file is absent.
  family(root/"Data");family(root/"DATA");family(root/"Assets");
  // Preserve the supported console extraction layouts until the guest
  // archive file API itself is replaced.
  const std::array legacy{root/"DATA"/"XENON",root/"Data"/"Xenon",root/"XENON"};
  for(const auto& base:legacy)family(base);
  family(root);
  // Historical detached root index beside the game executable.
  for(auto name:{"INDEX.IND","indexXBOX360.ind","index(1).ind","index(2).ind","index(3).ind"})
    for(const auto& base:legacy){add(root/name,base);add(root/name,base/"USENGLISH");add(root/name,base/"UKENGLISH");}
  return result;
}

template<class LoadPinnedIndex>
std::optional<std::filesystem::path> FindPinnedUsaIndexWithLoader(
    const std::filesystem::path& root,LoadPinnedIndex&& load_index) {
  for(const auto& location:OriginalArchiveLocations(root)) {
    try {
      (void)load_index(location.index);
      return location.index;
    } catch(const std::exception&) {}
  }
  return std::nullopt;
}
// This checks only the SHA-pinned USA index/table identity. It deliberately
// does not require or open MODELS.ARC, TEXTURES.ARC or TexStreams.ARC. Callers
// that load original resources must separately select and range-check a
// coherent archive family with FindGraphicsArchives/FindTextureArchives.
inline std::optional<std::filesystem::path> FindPinnedUsaIndex(
    const std::filesystem::path& root) {
  return FindPinnedUsaIndexWithLoader(
      root,Index::LoadPinnedUsaGraphicsArchive);
}
// A physical PC-style archive directory must be authenticated as one
// coherent USA data family before the remaining original file API can
// address it. Never choose an ordinary retail PC little-endian index.
template<class Verify>
std::filesystem::path VerifiedFlatDataDirectory(const std::filesystem::path& root,
                                                Verify&& verify) {
  if(root.empty())return {};
  std::error_code error;
  if(std::filesystem::exists(root/"DATA"/"XENON",error) || error)return {};
  if(std::filesystem::exists(root/"Data"/"Xenon",error) || error)return {};
  for(const auto& name:{"Data","Assets"}) {
    const auto dir=root/name;
    if(!IsArchiveFile(dir/"INDEX.IND") || !IsArchiveFile(dir/"MODELS.ARC") ||
       !IsArchiveFile(dir/"TEXTURES.ARC") || !IsArchiveFile(dir/"SHADEREF.ARC") ||
       !IsArchiveFile(dir/"OBJECTS.ARC") || !IsArchiveFile(dir/"QUICKDAT.ARC"))continue;
    if(verify(dir/"INDEX.IND"))return dir;
  }
  return {};
}
// Original extracted discs and owner-supplied archives may use the
// eight-character TEXSTREA spelling. Keep the candidate within the same
// authenticated resource family: the indexed LFXT/stream reader still
// validates every record, byte range and original mip descriptor.
inline std::filesystem::path OriginalTextureStreamArchive(const OriginalArchiveLocation& location) {
  for(const auto* name:{"TEXSTREAMS.ARC","TEXSTREAM.ARC","TexStreams.arc","TEXSTREA.ARC"}) {
    const auto candidate=location.directory/name;
    if(IsArchiveFile(candidate))return candidate;
  }
  return {};
}
// Native archive selection depends only on file paths and verified index
// data, not the application's transitional executable loader. The production
// entry point supplies the pinned USA index loader; the template is also used
// for synthetic layout tests without proprietary resource bytes.
struct GraphicsArchivePaths {
  std::filesystem::path index,models,textures,streams;
};
struct TextureArchivePaths {
  std::filesystem::path index,textures,streams;
};
template<class LoadIndex>
std::optional<GraphicsArchivePaths> FindGraphicsArchivesWithIndex(
    const std::filesystem::path& root,LoadIndex&& load_index) {
  std::optional<GraphicsArchivePaths> resident_only;
  for(const auto& location:hulk::eor::source::OriginalArchiveLocations(root)) {
    const auto& index=location.index;
    const auto& dir=location.directory;
    const auto models=dir/"MODELS.ARC";
    const auto textures=dir/"TEXTURES.ARC";
    if(!hulk::eor::source::IsArchiveFile(models) ||
       !hulk::eor::source::IsArchiveFile(textures))continue;
    const auto streams=hulk::eor::source::OriginalTextureStreamArchive(location);
    try {
      const auto parsed=load_index(index);
      const auto& groups=parsed.groups();
      if(!ArchiveCoversIndexedGroup(groups.at("Models"),models) ||
         !ArchiveCoversIndexedGroup(groups.at("Textures"),textures) ||
         (!streams.empty() && !ArchiveCoversIndexedGroup(groups.at("TexStreams"),streams)))
        continue;
      GraphicsArchivePaths candidate{index,models,textures,streams};
      // Prefer the complete indexed texture family rather than silently
      // choosing a resident-only directory before a later full pack.
      // Never borrow the streaming archive from a different family.
      if(!streams.empty())return candidate;
      if(!resident_only)resident_only=std::move(candidate);
    } catch(const std::exception&) {}
  }
  return resident_only;
}
// Texture-only resolver for callers whose model source is supplied by a
// separate provider. It authenticates the same USA index/texture/stream
// family but intentionally does not require MODELS.ARC.
template<class LoadIndex>
std::optional<TextureArchivePaths> FindTextureArchivesWithIndex(
    const std::filesystem::path& root,LoadIndex&& load_index) {
  std::optional<TextureArchivePaths> resident_only;
  for(const auto& location:hulk::eor::source::OriginalArchiveLocations(root)) {
    const auto& index=location.index;
    const auto& dir=location.directory;
    const auto textures=dir/"TEXTURES.ARC";
    if(!hulk::eor::source::IsArchiveFile(textures))continue;
    const auto streams=hulk::eor::source::OriginalTextureStreamArchive(location);
    try {
      const auto parsed=load_index(index);
      const auto& groups=parsed.groups();
      if(!ArchiveCoversIndexedGroup(groups.at("Textures"),textures) ||
         (!streams.empty() &&
          !ArchiveCoversIndexedGroup(groups.at("TexStreams"),streams)))
        continue;
      TextureArchivePaths candidate{index,textures,streams};
      if(!streams.empty())return candidate;
      if(!resident_only)resident_only=std::move(candidate);
    } catch(const std::exception&) {}
  }
  return resident_only;
}

inline std::filesystem::path OriginalWaveArchive(const OriginalArchiveLocation& location) {
  const auto direct=location.directory/"WAVEBANK.ARC";
  if(IsArchiveFile(direct))return direct;
  // Localized project banks may share the parent wave archive.
  const auto leaf=location.directory.filename();
  if(leaf=="USENGLISH" || leaf=="UKENGLISH"){
    const auto shared=location.directory.parent_path()/"WAVEBANK.ARC";
    if(IsArchiveFile(shared))return shared;
  }
  return {};
}
} // namespace hulk::eor::source
