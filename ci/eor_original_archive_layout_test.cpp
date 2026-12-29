#include "../native_port/src/eor_original_archive_layout.h"
#include "../native_port/src/eor_archive.h"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
using namespace hulk::eor::source;
namespace fs=std::filesystem;
static void Check(bool ok){if(!ok)std::abort();}
int main(){
  const auto root=fs::temp_directory_path()/("hulk-layout-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  struct Cleanup {fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{root};
  const auto put=[&](const fs::path& p){fs::create_directories(p.parent_path());std::ofstream(p).put('x');};
  Check(OriginalArchiveLocations({}).empty());Check(OriginalArchiveLocations(root).empty());
  // An authenticated index alone cannot make a truncated ARC usable.
  {
    using hulk::eor::ArchiveCoversIndexedGroup;
    using hulk::eor::Resource;
    const auto archive=root/"ranges"/"MODELS.ARC";
    const std::array<Resource,2> records{{{1,4,8,0},{2,12,4,0}}};
    Check(!ArchiveCoversIndexedGroup(records,archive));
    put(archive);
    Check(!ArchiveCoversIndexedGroup(records,archive));
    fs::resize_file(archive,15);
    Check(!ArchiveCoversIndexedGroup(records,archive));
    fs::resize_file(archive,16);
    Check(ArchiveCoversIndexedGroup(records,archive));
    const std::array<Resource,1> overflow{{{3,UINT32_MAX,2,0}}};
    Check(!ArchiveCoversIndexedGroup(overflow,archive));
    Check(!ArchiveCoversIndexedGroup(std::span<const Resource>{},archive));
  }

  const auto flat_root=root/"flat";
  const auto flat=flat_root/"Data";
  const auto approve=[](const fs::path&){return true;};
  const auto reject=[](const fs::path&){return false;};
  Check(VerifiedFlatDataDirectory(flat_root,approve).empty());
  for(const auto* file:{"INDEX.IND","MODELS.ARC","TEXTURES.ARC","SHADEREF.ARC","OBJECTS.ARC","QUICKDAT.ARC"})
    put(flat/file);
  Check(VerifiedFlatDataDirectory(flat_root,approve)==flat);
  Check(VerifiedFlatDataDirectory(flat_root,reject).empty());
  fs::create_directories(flat_root/"DATA"/"XENON");
  Check(VerifiedFlatDataDirectory(flat_root,approve).empty());
  fs::remove_all(flat_root/"DATA"/"XENON");
  fs::remove(flat/"MODELS.ARC");
  Check(VerifiedFlatDataDirectory(flat_root,approve).empty());
  put(root/"Data"/"INDEX.IND");put(root/"Data"/"WAVEBANK.ARC");
  put(root/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND");put(root/"DATA"/"XENON"/"WAVEBANK.ARC");
  put(root/"Assets"/"INDEX.IND");put(root/"index(2).ind");put(root/"index(3).ind");
  auto choices=OriginalArchiveLocations(root);
  Check(!choices.empty()&&choices.front()==OriginalArchiveLocation{root/"Data"/"INDEX.IND",root/"Data"});
  Check(OriginalWaveArchive(choices.front())==root/"Data"/"WAVEBANK.ARC");
  Check(OriginalTextureStreamArchive(choices.front()).empty());
  put(root/"DATA"/"XENON"/"TEXSTREA.ARC");
  Check(OriginalTextureStreamArchive(choices.front()).empty());
  const OriginalArchiveLocation source_streams{root/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND",root/"DATA"/"XENON"};
  Check(OriginalTextureStreamArchive(source_streams)==root/"DATA"/"XENON"/"TEXSTREA.ARC");
  put(root/"Data"/"TEXSTREA.ARC");
  Check(OriginalTextureStreamArchive(choices.front())==root/"Data"/"TEXSTREA.ARC");
  put(root/"Data"/"TEXSTREAMS.ARC");
  Check(OriginalTextureStreamArchive(choices.front())==root/"Data"/"TEXSTREAMS.ARC");
  const auto has=[&](fs::path i,fs::path d){return std::find(choices.begin(),choices.end(),OriginalArchiveLocation{i,d})!=choices.end();};
  Check(has(root/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND",root/"DATA"/"XENON"));
  Check(has(root/"index(2).ind",root/"DATA"/"XENON"));
  Check(has(root/"index(3).ind",root/"DATA"/"XENON"));
  Check(!has(root/"Data"/"INDEX.IND",root/"Assets"));
  Check(!has(root/"Data"/"INDEX.IND",root/"DATA"/"XENON"));
  Check(OriginalWaveArchive({root/"DATA"/"XENON"/"USENGLISH"/"INDEX.IND",root/"DATA"/"XENON"/"USENGLISH"})==root/"DATA"/"XENON"/"WAVEBANK.ARC");
  Check(OriginalWaveArchive({root/"Assets"/"INDEX.IND",root/"Assets"}).empty());
  // The renderer's actual selection routine can run without a default.xex
  // or any SDK. Keep resident-only fallback but prefer a complete stream
  // family, never borrow a stream from another directory.
  struct FixtureIndex {
    std::map<std::string,std::vector<hulk::eor::Resource>> tables{
      {"Models",{{1,4,4,0}}},{"Textures",{{2,4,4,0}}},{"TexStreams",{{3,4,4,0}}}};
    const auto& groups() const {return tables;}
  };
  const auto install=root/"native";
  const auto resident=install/"Data";
  const auto complete=install/"Assets";
  for(const auto& dir:{resident,complete}) {
    for(const auto* name:{"INDEX.IND","MODELS.ARC","TEXTURES.ARC"}) {
      put(dir/name);fs::resize_file(dir/name,8);
    }
  }
  const auto load=[](const fs::path&){return FixtureIndex{};};
  auto selected=FindGraphicsArchivesWithIndex(install,load);
  Check(selected && selected->models==resident/"MODELS.ARC" && selected->streams.empty());
  put(complete/"TEXSTREAMS.ARC");fs::resize_file(complete/"TEXSTREAMS.ARC",8);
  selected=FindGraphicsArchivesWithIndex(install,load);
  Check(selected && selected->models==complete/"MODELS.ARC" &&
        selected->streams==complete/"TEXSTREAMS.ARC");
  fs::resize_file(complete/"TEXSTREAMS.ARC",7);
  selected=FindGraphicsArchivesWithIndex(install,load);
  Check(selected && selected->models==resident/"MODELS.ARC" && selected->streams.empty());
  const auto reject_index=[](const fs::path&)->FixtureIndex {
    throw std::runtime_error("fixture index rejected");
  };
  Check(!FindGraphicsArchivesWithIndex(install,reject_index));
  Check(!fs::exists(install/"default.xex"));
  put(root/"Data"/"USENGLISH"/"INDEX.IND");
  choices=OriginalArchiveLocations(root);
  Check(has(root/"Data"/"USENGLISH"/"INDEX.IND",root/"Data"));
}
