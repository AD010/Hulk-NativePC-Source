#include "../native_port/src/eor_native_archive_source.h"

#include <array>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace hulk::eor;
using namespace hulk::eor::world;

namespace {
void Word(std::vector<std::byte>& bytes,uint32_t value,bool big) {
  for(unsigned i=0;i<4;++i) {
    const unsigned shift=big?(3u-i)*8u:i*8u;
    bytes.push_back(std::byte((value>>shift)&0xffu));
  }
}
void SetWord(std::vector<std::byte>& bytes,size_t offset,uint32_t value,bool big) {
  for(unsigned i=0;i<4;++i) {
    const unsigned shift=big?(3u-i)*8u:i*8u;
    bytes.at(offset+i)=std::byte((value>>shift)&0xffu);
  }
}
void Text(std::vector<std::byte>& bytes,std::string_view value) {
  for(unsigned char c:value)bytes.push_back(std::byte(c));
}
std::vector<std::byte> Model() {
  std::vector<std::byte> bytes{std::byte{0},std::byte{1}};
  bytes.insert(bytes.end(),4,std::byte{0});
  Text(bytes,"test_model");
  bytes.push_back(std::byte{0});
  bytes.push_back(std::byte{0}); // regular Xbox model
  Word(bytes,1u,true);
  Text(bytes,"blinn1");
  bytes.push_back(std::byte{0});
  bytes.insert(bytes.end(),64,std::byte{0});
  return bytes;
}
std::vector<std::byte> IndexBytes(uint32_t hash,uint32_t length) {
  std::vector<std::byte> bytes;
  Word(bytes,4u,true); // Models + Textures, two groups.
  for(unsigned i=0;i<5;++i)Word(bytes,0u,true);
  std::array<uint32_t,5> offsets{};
  offsets[0]=static_cast<uint32_t>(bytes.size());
  Text(bytes,"Models");bytes.push_back(std::byte{0});
  offsets[1]=static_cast<uint32_t>(bytes.size());
  Word(bytes,1u,true);Word(bytes,hash,true);
  Word(bytes,4u,true);Word(bytes,length,true);Word(bytes,0u,true);
  offsets[2]=static_cast<uint32_t>(bytes.size());
  Text(bytes,"Textures");bytes.push_back(std::byte{0});
  offsets[3]=static_cast<uint32_t>(bytes.size());
  Word(bytes,0u,true);
  offsets[4]=static_cast<uint32_t>(bytes.size());
  Word(bytes,0x12345678u,true); // footer is opaque to this resource reader
  for(size_t i=0;i<offsets.size();++i)SetWord(bytes,4u+i*4u,offsets[i],true);
  return bytes;
}
void Save(const std::filesystem::path& path,std::span<const std::byte> bytes) {
  std::ofstream file(path,std::ios::binary|std::ios::trunc);
  if(!file)throw std::runtime_error("Cannot create archive-source test file");
  file.write(reinterpret_cast<const char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  file.close();
  if(!file)throw std::runtime_error("Cannot finish archive-source test file");
}
struct TempDirectory {
  std::filesystem::path path;
  TempDirectory() {
    path=std::filesystem::temp_directory_path()/
        ("hulk-native-pc-archive-source-"+
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!std::filesystem::create_directories(path))
      throw std::runtime_error("Cannot create archive-source test directory");
  }
  ~TempDirectory() noexcept {
    std::error_code error;
    std::filesystem::remove_all(path,error);
  }
};
}
int main() {
  const auto model_bytes=Model();
  const auto hash=ResourceHash("test_model");
  const auto index=Index::Decode(IndexBytes(hash,static_cast<uint32_t>(model_bytes.size())));
  TempDirectory temp;
  const auto archive=temp.path/"MODELS.ARC";
  std::vector<std::byte> archive_bytes(4u,std::byte{0});
  archive_bytes.insert(archive_bytes.end(),model_bytes.begin(),model_bytes.end());
  Save(archive,archive_bytes);

  ArchiveModelSource source(index,archive);
  assert(source.IndexedModelCount()==1u);
  auto loaded=source.Load(hash);
  assert(loaded);
  assert(loaded->model.original_resource_hash==hash);
  assert(loaded->model.source.platform==model::Platform::Xbox360);
  assert(loaded->model.source.model_name=="test_model");
  assert(loaded->original_surfaces.size()==1u);
  assert(loaded->original_surfaces[0].original_material_name=="blinn1");
  assert(loaded->decoded_meshes.empty()); // This fixture contains a model header/surface only.
  assert(!source.Load(hash+1u));

  // Every read revalidates the original source header; corrupted archive
  // bytes never become a native resident model.
  archive_bytes[4]=std::byte{0xff};
  Save(archive,archive_bytes);
  bool rejected=false;
  try {(void)source.Load(hash);}
  catch(const std::invalid_argument&) {rejected=true;}
  assert(rejected);

  std::puts("[HULK/NATIVEPC-ARC] indexed source model lookup: PASS");
  return 0;
}
