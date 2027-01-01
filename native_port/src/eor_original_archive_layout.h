#pragma once
#include "eor_archive.h"
#include <algorithm>
#include <optional>
#include <exception>
#include <array>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <fstream>
#include <limits>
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

// Full USA INDEX.IND contains 26 named groups. Twenty have archive payloads;
// the six zero-entry groups are intentionally absent from the filesystem.
struct IndexedArchiveGroupSpec { const char* group; std::size_t expected_count; const char* archive_name; };
inline constexpr std::array<IndexedArchiveGroupSpec,26> kUsaOriginalArchiveGroupSpecs{{
  {"Objects",3938u,"OBJECTS.ARC"},{"QuickDatas",3364u,"QUICKDAT.ARC"},
  {"QDMetadatas",614u,"QDMETADA(2).ARC"},{"PclEffects",365u,"PCLEFFEC.ARC"},
  {"Actions",0u,""},{"Skeletons",119u,"SKELETON(1).ARC"},
  {"Models",4174u,"MODELS.ARC"},{"Havoks",1582u,"HAVOKS(1).ARC"},
  {"HavokMopps",1018u,"HAVOKMOP(1).ARC"},{"NavMeshes",0u,""},
  {"Animations",2015u,"ANIMATIO.ARC"},{"Fonts",1u,"FONTS.ARC"},
  {"Shaders",0u,""},{"ShaderEffects",233u,"SHADEREF.ARC"},
  {"Textures",6669u,"TEXTURES.ARC"},{"Sounds",1507u,"SOUNDS.ARC"},
  {"PS2Sounds",0u,""},{"Samples",0u,""},{"AudioStreams",0u,""},
  {"Binaries",1u,"BINARIES.ARC"},{"TexStreams",5836u,"TEXSTREA.ARC"},
  {"SurfaceDatas",12u,"SURFACED.ARC"},{"ToneMapCurves",25u,"TONEMAPC(1).ARC"},
  {"Datasets",1114u,"DATASETS.ARC"},{"FmodProjects",373u,"FMODPROJ.ARC"},
  {"WaveBanks",387u,"WAVEBANK.ARC"}
}};
inline constexpr std::size_t kUsaOriginalNonEmptyArchiveCount=20u;
inline constexpr std::size_t kUsaOriginalIndexedResourceCount=33347u;

inline bool ArchiveCoversIndexedGroupStrict(
    std::span<const hulk::eor::Resource> records,
    const std::filesystem::path& archive) {
  if(records.empty() || archive.empty())return false;
  std::error_code error;
  const auto bytes=std::filesystem::file_size(archive,error);
  if(error || bytes<4u)return false;

  std::vector<hulk::eor::Resource> ordered(records.begin(),records.end());
  std::uint64_t indexed_end=0u;
  for(const auto& record:ordered) {
    const std::uint64_t end=std::uint64_t(record.offset)+std::uint64_t(record.size);
    if(record.offset<4u || !record.size || end>bytes)return false;
    indexed_end=(std::max)(indexed_end,end);
  }
  std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b) {
    if(a.offset!=b.offset)return a.offset<b.offset;
    return a.size<b.size;
  });
  for(std::size_t i=1;i<ordered.size();++i) {
    const std::uint64_t previous_end=
        std::uint64_t(ordered[i-1].offset)+ordered[i-1].size;
    if(std::uint64_t(ordered[i].offset)<previous_end)return false;
  }

  // Xbox and PC ARC containers use a little-endian first DWORD containing
  // the exact maximum indexed payload end. This identity is independent of
  // the resource payload byte order (Xbox resource bodies are big-endian).
  // Check it so a range-compatible ARC from another index family cannot be
  // selected merely because its file is large enough.
  if(indexed_end>std::numeric_limits<std::uint32_t>::max())return false;
  std::array<unsigned char,4> header{};
  std::ifstream file(archive,std::ios::binary);
  if(!file.read(reinterpret_cast<char*>(header.data()),static_cast<std::streamsize>(header.size())))return false;
  const std::uint32_t declared_end=std::uint32_t(header[0])|
      (std::uint32_t(header[1])<<8u)|(std::uint32_t(header[2])<<16u)|
      (std::uint32_t(header[3])<<24u);
  return declared_end==indexed_end;
}

struct IndexedArchiveInventory {
  std::filesystem::path directory;
  std::map<std::string,std::filesystem::path> archives;
  std::map<std::string,std::vector<hulk::eor::Resource>> indexed_groups;
  std::vector<std::string> missing_groups;
  std::size_t indexed_group_count=0,indexed_resource_count=0,nonempty_group_count=0;
  bool index_census_valid=false,complete=false;
  // complete means all 26 USA groups and all 20 canonical ARC paths are
  // present, every record range is in-bounds/non-overlapping, and each ARC
  // header extent equals the maximum indexed payload end. This is structural
  // integrity, not a cryptographic hash of the complete ARC file bytes.
  [[nodiscard]] bool HasArchive(std::string_view group) const { return archives.contains(std::string(group)); }
  [[nodiscard]] std::vector<std::byte> Read(std::string_view group,std::uint32_t hash,std::size_t maximum_size=256u<<20) const {
    if(!index_census_valid)throw std::logic_error("Original USA archive inventory has no authenticated 26-group census");
    const auto gi=indexed_groups.find(std::string(group));
    if(gi==indexed_groups.end())throw std::out_of_range("Archive group is not present in the authenticated USA index");
    const auto ai=archives.find(std::string(group));
    if(ai==archives.end())throw std::runtime_error("Original USA archive group has no complete physical ARC: "+std::string(group));
    const auto& records=gi->second;
    const auto it=std::lower_bound(records.begin(),records.end(),hash,[](const auto& r,std::uint32_t h){return r.hash<h;});
    if(it==records.end() || it->hash!=hash)throw std::out_of_range("Resource hash is not present in the requested authenticated USA group");
    return hulk::eor::ReadResource(ai->second,*it,maximum_size);
  }
};

inline IndexedArchiveInventory ResolveIndexedArchiveInventory(const std::filesystem::path& selected_directory, const std::map<std::string,std::vector<hulk::eor::Resource>>& groups) {
  IndexedArchiveInventory out;
  if(selected_directory.empty())return out;
  std::error_code error;
  out.directory=std::filesystem::weakly_canonical(selected_directory,error);
  if(error || out.directory.empty() || !std::filesystem::is_directory(out.directory,error) || error){out.directory.clear();return out;}
  out.indexed_groups=groups;
  out.indexed_group_count=groups.size();
  out.index_census_valid=(groups.size()==kUsaOriginalArchiveGroupSpecs.size());
  for(const auto& spec:kUsaOriginalArchiveGroupSpecs){
    const auto gi=groups.find(spec.group);
    if(gi==groups.end()){out.index_census_valid=false;out.missing_groups.emplace_back(spec.group);continue;}
    out.indexed_resource_count+=gi->second.size();
    if(gi->second.size()!=spec.expected_count){out.index_census_valid=false;out.missing_groups.emplace_back(spec.group);continue;}
    if(!spec.expected_count)continue;
    ++out.nonempty_group_count;
    std::filesystem::path archive;
    if(std::string_view(spec.group)=="TexStreams")archive=out.directory/"TEXSTREA.ARC";
    else if(std::string_view(spec.group)=="WaveBanks")archive=OriginalWaveArchive(OriginalArchiveLocation{{},out.directory});
    else archive=out.directory/spec.archive_name;
    if(!ArchiveCoversIndexedGroupStrict(gi->second,archive)){out.missing_groups.emplace_back(spec.group);continue;}
    out.archives.emplace(spec.group,std::move(archive));
  }
  for(const auto& [name,records]:groups){
    (void)records;
    if(std::none_of(kUsaOriginalArchiveGroupSpecs.begin(),kUsaOriginalArchiveGroupSpecs.end(),[&](const auto& spec){return name==spec.group;})){out.index_census_valid=false;out.missing_groups.emplace_back(name);}
  }
  out.complete=out.index_census_valid && out.nonempty_group_count==kUsaOriginalNonEmptyArchiveCount && out.archives.size()==kUsaOriginalNonEmptyArchiveCount && out.missing_groups.empty();
  return out;
}
} // namespace hulk::eor::source
