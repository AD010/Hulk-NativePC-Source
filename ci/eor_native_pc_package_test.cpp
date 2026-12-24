#include "../native_port/src/eor_native_pc_package.h"
#include "../native_port/src/eor_original_material_candidate_index.h"
#include "../native_port/src/eor_crc32.h"
#include "../native_port/src/eor_original_model_upload.h"
#include <array>
#include <algorithm>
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
  std::fprintf(stderr,"[HULK/TEST] %s:%d: %s\n",__FILE__,__LINE__,#check); \
  std::fflush(stderr); std::abort(); } } while(false)
using namespace hulk::eor;
using namespace hulk::eor::world;
namespace {
void U32(std::vector<std::byte>& b,uint32_t v) {
  for(unsigned i=0;i<4;++i)b.push_back(std::byte((v>>(8u*i))&255u));
}
void U64(std::vector<std::byte>& b,uint64_t v) {U32(b,uint32_t(v));U32(b,uint32_t(v>>32));}
void Text(std::vector<std::byte>& b,std::string_view s) {
  for(char c:s)b.push_back(std::byte(static_cast<uint8_t>(c)));
}
std::vector<std::byte> Payload() {
  std::vector<std::byte> b;
  Text(b,"HMPAYL01");
  U32(b,1);U32(b,64);U32(b,0x12345678);U32(b,1);U32(b,0);
  U32(b,2);U32(b,1);U32(b,10);U32(b,5);U32(b,0);
  U64(b,128);U64(b,24);
  Text(b,"test_model");Text(b,"blinn");
  // Surface: one indexed texture candidate, with no game bytes in package.
  U32(b,0);U32(b,7);U64(b,24);U32(b,5);U32(b,1);Text(b,"blinn");
  U32(b,0x87654321);U32(b,56);U32(b,0x87654321);U32(b,4);U32(b,64);U32(b,0);
  // A second textureless surface must still be represented in the HPK index.
  U32(b,1);U32(b,3);U64(b,64);U32(b,4);U32(b,0);Text(b,"spec");
  // Mesh directory, four positions, six indices, one normalized host attribute.
  U64(b,10);U64(b,33);U64(b,45);U32(b,24);U32(b,4);
  U32(b,4);U32(b,6);U32(b,1);
  const float points[4][3]={{0,0,0},{1,0,0},{1,1,0},{0,1,0}};
  for(const auto& point:points)for(float f:point)U32(b,std::bit_cast<uint32_t>(f));
  for(uint32_t i:{0u,1u,2u,0u,2u,3u})U32(b,i);
  b.push_back(std::byte{2});b.push_back(std::byte{0});b.push_back(std::byte{0});b.push_back(std::byte{0});U32(b,4);
  const float uv[4][4]={{0,0,0,0},{1,0,0,0},{1,1,0,0},{0,1,0,0}};
  for(const auto& vertex:uv)for(float f:vertex)U32(b,std::bit_cast<uint32_t>(f));
  return b;
}
std::filesystem::path WritePackage(std::vector<std::byte> payload) {
  const auto path=std::filesystem::temp_directory_path()/
      ("hulk-native-pc-model-"+std::to_string(
      std::chrono::steady_clock::now().time_since_epoch().count())+".hpk");
  std::vector<std::byte> directory;
  U32(directory,0x12345678);U32(directory,BufferCrc32(payload));
  const uint64_t offset=kNativePcModelPackageHeaderBytes+kNativePcModelPackageDirectoryEntryBytes;
  U64(directory,offset);U64(directory,payload.size());
  std::vector<std::byte> out;
  Text(out,"HULKMPK1");U32(out,1);U32(out,32);U32(out,1);U32(out,24);
  U32(out,BufferCrc32(directory));U32(out,0);
  out.insert(out.end(),directory.begin(),directory.end());
  out.insert(out.end(),payload.begin(),payload.end());
  std::ofstream file(path,std::ios::binary|std::ios::trunc);
  file.write(reinterpret_cast<const char*>(out.data()),static_cast<std::streamsize>(out.size()));
  file.close();
  if(!file)throw std::runtime_error("Could not write PC model package test fixture");
  return path;
}
template<class F>void Reject(F f) {
  bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}
  assert(rejected);
}
struct FakeGpu final : model::NativeMeshUploadBackend {
  uint64_t next=0;std::vector<uint64_t> released;
  uint64_t UploadPositions(std::span<const model::NativePosition> x)override {assert(x.size()==4);return ++next;}
  uint64_t UploadOriginalVertexStream(std::span<const std::byte>)override {assert(false);return 0;}
  uint64_t UploadIndices(std::span<const uint32_t> x)override {assert(x.size()==6);return ++next;}
  uint64_t UploadDecodedAttributes(std::span<const model::HostAttribute> x)override {assert(x.size()==4);return ++next;}
  void ReleaseBuffer(uint64_t h)noexcept override {released.push_back(h);}
};
}
int main() {
  const auto path=WritePackage(Payload());
  struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove(path,e);}} cleanup{path};
  NativePcPackageModelSource source(path);
  assert(source.IndexedModelCount()==1);
  {
    const auto references=source.ReadSurfaceTextureReferences();
    assert(references.size()==2);
    assert((references[0]==NativePcSurfaceTextureReference{0x12345678u,0u,0x87654321u}));
    assert((references[1]==NativePcSurfaceTextureReference{0x12345678u,1u,0u}));
    OriginalMaterialCandidateIndex candidates;
    candidates.LoadFromNativePcPackage(source,1u,2u,1u);
    assert(candidates.IsNativePcPackage() && candidates.LinkCount()==1u);
    const auto package_digest=candidates.OriginalIndexDigest();
    assert(std::all_of(package_digest.begin(),package_digest.end(),
                       [](uint8_t value){return value==0u;}));
    std::array<uint32_t,16> texture_keys{};
    texture_keys[0]=0x87654321u;
    const auto owners=candidates.FindLiveSurfaceCandidates(texture_keys,1u);
    assert(owners.size()==1u && (owners[0]==OriginalSurfaceCandidate{0x12345678u,0u}));
  }
  assert(!source.Load(0x12345679));
  auto loaded=source.Load(0x12345678);
  assert(loaded && loaded->model.native_pc_package_payload &&
         loaded->model.bytes.empty() && loaded->model.original_source_size==128);
  assert(loaded->model.source.model_name=="test_model");
  assert(loaded->original_surfaces.size()==2 &&
         loaded->original_surfaces[0].indexed_texture_references.size()==1 &&
         loaded->original_surfaces[1].indexed_texture_references.empty());
  assert(loaded->decoded_meshes.size()==1 &&
         loaded->decoded_meshes[0].native_pc_package_payload &&
         loaded->decoded_meshes[0].original_vertex_stream.empty() &&
         loaded->decoded_meshes[0].host_attributes.size()==1);
  FakeGpu gpu;
  {
    auto uploaded=model::UploadOriginalModel(std::move(*loaded),gpu);
    assert(uploaded.meshes.meshes().size()==1);
    const auto& mesh=uploaded.meshes.meshes()[0];
    assert(mesh.original_source_vertex_bytes.empty() &&
           mesh.original_attribute_declarations.empty() &&
           mesh.original_vertex_stream_buffer==0);
    assert(mesh.decoded_attribute_buffers.size()==1);
  }
  assert(gpu.next==3 && gpu.released.size()==3);
  // Directory corruption must fail before the first source load.
  {
    std::fstream file(path,std::ios::binary|std::ios::in|std::ios::out);
    file.seekp(40);file.put(char{0x77});
  }
  Reject([&]{NativePcPackageModelSource invalid(path);});
  // A correctly indexed, but altered payload is rejected by its per-model CRC.
  const auto corrupt=WritePackage(Payload());
  {
    std::fstream file(corrupt,std::ios::binary|std::ios::in|std::ios::out);
    file.seekp(static_cast<std::streamoff>(32+24+64+1));file.put(char{0x7f});
  }
  struct CleanupCorrupt {std::filesystem::path path;~CleanupCorrupt(){std::error_code e;std::filesystem::remove(path,e);}} cleanup_corrupt{corrupt};
  NativePcPackageModelSource corrupt_source(corrupt);
  Reject([&]{(void)corrupt_source.Load(0x12345678);});
  Reject([&]{(void)corrupt_source.ReadSurfaceTextureReferences();});
}
