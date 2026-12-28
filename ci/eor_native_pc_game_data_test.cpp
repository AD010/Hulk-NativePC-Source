#include "../native_port/src/eor_native_pc_game_data.h"
#include "../native_port/src/eor_crc32.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <cstdio>
#include <cstdlib>

#undef assert
#define assert(check) do { if (!(check)) { \
  std::fprintf(stderr,"[HULK/TEST] %s:%d: %s\\n",__FILE__,__LINE__,#check); \
  std::fflush(stderr); std::abort(); } } while(false)

namespace {
using hulk::eor::BufferCrc32;
using hulk::eor::world::NativePcGameDataCatalog;

void U32(std::vector<std::byte>& bytes,std::uint32_t value) {
  for(unsigned lane=0;lane<4;++lane)
    bytes.push_back(std::byte((value>>(lane*8u))&0xffu));
}
void U64(std::vector<std::byte>& bytes,std::uint64_t value) {
  U32(bytes,static_cast<std::uint32_t>(value));
  U32(bytes,static_cast<std::uint32_t>(value>>32u));
}
void Text(std::vector<std::byte>& bytes,std::string_view value) {
  for(unsigned char c:value)bytes.push_back(std::byte(c));
}
void WriteFile(const std::filesystem::path& path,const std::vector<std::byte>& bytes) {
  std::ofstream stream(path,std::ios::binary|std::ios::trunc);
  if(!stream)throw std::runtime_error("Cannot create NativePC fixture");
  stream.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  stream.close();
  if(!stream)throw std::runtime_error("Cannot finish NativePC fixture");
}
std::vector<std::byte> ModelPayload(std::uint32_t texture_hash) {
  std::vector<std::byte> bytes;
  Text(bytes,"HMPAYL01");
  U32(bytes,1);U32(bytes,64);U32(bytes,0x12345678);U32(bytes,1);U32(bytes,0);
  U32(bytes,2);U32(bytes,1);U32(bytes,10);U32(bytes,5);U32(bytes,0);
  U64(bytes,128);U64(bytes,24);
  Text(bytes,"test_model");Text(bytes,"blinn");
  U32(bytes,0);U32(bytes,7);U64(bytes,24);U32(bytes,5);U32(bytes,1);Text(bytes,"blinn");
  U32(bytes,texture_hash);U32(bytes,56);U32(bytes,texture_hash);U32(bytes,4);U32(bytes,64);U32(bytes,0);
  U32(bytes,1);U32(bytes,3);U64(bytes,64);U32(bytes,4);U32(bytes,0);Text(bytes,"spec");
  U64(bytes,10);U64(bytes,33);U64(bytes,45);U32(bytes,24);U32(bytes,4);
  U32(bytes,4);U32(bytes,6);U32(bytes,1);
  const float positions[4][3]={{0,0,0},{1,0,0},{1,1,0},{0,1,0}};
  for(const auto& position:positions)for(float f:position)U32(bytes,std::bit_cast<std::uint32_t>(f));
  for(std::uint32_t index:{0u,1u,2u,0u,2u,3u})U32(bytes,index);
  bytes.push_back(std::byte{2});bytes.push_back(std::byte{0});
  bytes.push_back(std::byte{0});bytes.push_back(std::byte{0});U32(bytes,4);
  const float uv[4][4]={{0,0,0,0},{1,0,0,0},{1,1,0,0},{0,1,0,0}};
  for(const auto& vertex:uv)for(float f:vertex)U32(bytes,std::bit_cast<std::uint32_t>(f));
  return bytes;
}
std::vector<std::byte> ModelPackage(std::uint32_t texture_hash) {
  const auto payload=ModelPayload(texture_hash);
  std::vector<std::byte> directory;
  U32(directory,0x12345678);U32(directory,BufferCrc32(payload));
  U64(directory,56);U64(directory,payload.size());
  std::vector<std::byte> package;
  Text(package,"HULKMPK1");U32(package,1);U32(package,32);
  U32(package,1);U32(package,24);U32(package,BufferCrc32(directory));U32(package,0);
  package.insert(package.end(),directory.begin(),directory.end());
  package.insert(package.end(),payload.begin(),payload.end());
  return package;
}
std::vector<std::byte> Dds() {
  std::vector<std::byte> bytes(164,std::byte{0});
  const auto patch=[&](std::size_t offset,std::uint32_t value) {
    for(unsigned lane=0;lane<4;++lane)
      bytes[offset+lane]=std::byte((value>>(lane*8u))&0xffu);
  };
  patch(0,0x20534444);patch(4,124);patch(8,0x100f);
  patch(12,2);patch(16,2);patch(20,8);patch(28,1);
  patch(76,32);patch(80,4);patch(84,0x30315844);
  patch(108,0x1000);patch(128,87);patch(132,3);patch(140,1);
  for(std::uint32_t i=0;i<16;++i)bytes[148+i]=std::byte(i);
  return bytes;
}
std::vector<std::byte> TexturePackage(std::uint32_t texture_hash) {
  const auto payload=Dds();
  std::vector<std::byte> directory;
  U32(directory,texture_hash);U32(directory,BufferCrc32(payload));
  U64(directory,56);U64(directory,payload.size());
  std::vector<std::byte> package;
  Text(package,"HULKTPK1");U32(package,1);U32(package,32);
  U32(package,1);U32(package,24);U32(package,BufferCrc32(directory));U32(package,0);
  package.insert(package.end(),directory.begin(),directory.end());
  package.insert(package.end(),payload.begin(),payload.end());
  return package;
}
struct TempDirectory {
  std::filesystem::path path;
  TempDirectory() {
    path=std::filesystem::temp_directory_path()/
      ("hulk-native-pc-catalog-"+std::to_string(
       std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!std::filesystem::create_directories(path))
      throw std::runtime_error("Cannot create NativePC catalog fixture directory");
  }
  ~TempDirectory() noexcept {std::error_code error;std::filesystem::remove_all(path,error);}
};
template<class F>std::string Reject(F&& action) {
  try {action();}
  catch(const std::exception& error) {return error.what();}
  assert(false && "NativePC catalog validation unexpectedly accepted incomplete package pair");
  return {};
}
}
int main() {
  constexpr std::uint32_t model_hash=0x12345678u;
  constexpr std::uint32_t texture_hash=0x87654321u;
  TempDirectory valid;
  WriteFile(valid.path/"models.hpk",ModelPackage(texture_hash));
  WriteFile(valid.path/"textures.hpk",TexturePackage(texture_hash));
  // Presence of legacy-named Xbox files must never switch the production
  // catalog away from the verified NativePC package providers.
  const std::vector<std::byte> invalid_legacy_source{
      std::byte{0x58},std::byte{0x42},std::byte{0x4F},std::byte{0x58}};
  WriteFile(valid.path/"INDEX.IND",invalid_legacy_source);
  WriteFile(valid.path/"MODELS.ARC",invalid_legacy_source);
  WriteFile(valid.path/"TEXTURES.ARC",invalid_legacy_source);
  WriteFile(valid.path/"TEXSTREA.ARC",invalid_legacy_source);
  {
    NativePcGameDataCatalog catalog(valid.path);
    assert(!catalog.UsesOriginalArchiveModelSource());
    assert(catalog.ModelCount()==1u);
    assert(catalog.TextureCount()==1u);
    assert(catalog.SurfaceCount()==2u);
    assert(catalog.TextureReferenceCount()==1u);
    auto source=catalog.TakeModelSource();
    auto loaded=source->Load(model_hash);
    assert(loaded && loaded->original_surfaces.size()==2u);
    assert(loaded->original_surfaces[0].indexed_texture_references.size()==1u);
    assert(loaded->original_surfaces[0].indexed_texture_references[0].original_texture_hash==texture_hash);
  }

  TempDirectory missing;
  WriteFile(missing.path/"models.hpk",ModelPackage(texture_hash));
  WriteFile(missing.path/"textures.hpk",TexturePackage(texture_hash+1u));
  {
    NativePcGameDataCatalog catalog(missing.path);
    assert(catalog.ModelCount()==1u && catalog.TextureCount()==1u);
    assert(catalog.TextureReferenceCount()==1u);
    assert(catalog.MissingTextureReferenceCount()==1u);
    assert(!catalog.ContainsTexture(texture_hash));
    assert(catalog.ContainsTexture(texture_hash+1u));
  }

  TempDirectory damaged;
  WriteFile(damaged.path/"models.hpk",ModelPackage(texture_hash));
  WriteFile(damaged.path/"textures.hpk",TexturePackage(texture_hash));
  {
    std::fstream file(damaged.path/"models.hpk",std::ios::binary|std::ios::in|std::ios::out);
    file.seekp(56);
    file.put('X');
  }
  // Corrupt the indexed payload after the package directory has been written.
  // Catalog startup validates model payload CRC before trusting its texture map.
  const auto damaged_error=Reject([&]{NativePcGameDataCatalog catalog(damaged.path);});
  assert(damaged_error.find("CRC")!=std::string::npos);

  std::puts("NativePC package cross-reference validation PASS");
  return 0;
}
