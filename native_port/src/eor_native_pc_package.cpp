#include "eor_native_pc_package.h"
#include "eor_crc32.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <span>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
namespace hulk::eor::world {
namespace {
constexpr std::array<std::byte,8> kPackageMagic{
  std::byte{'H'},std::byte{'U'},std::byte{'L'},std::byte{'K'},
  std::byte{'M'},std::byte{'P'},std::byte{'K'},std::byte{'1'}};
constexpr std::array<std::byte,8> kPayloadMagic{
  std::byte{'H'},std::byte{'M'},std::byte{'P'},std::byte{'A'},
  std::byte{'Y'},std::byte{'L'},std::byte{'0'},std::byte{'1'}};
constexpr uint64_t kMaxPackagePayload=64ull<<20;
constexpr uint64_t kMaxSourceModelBytes=32ull<<20;
constexpr uint32_t kMaxModels=16384;
constexpr uint32_t kMaxSurfaces=1024;
constexpr uint32_t kMaxMeshes=4096;
constexpr uint32_t kMaxAttributeSlots=15;
constexpr uint32_t kMaxTextureReferences=65536;
uint32_t U32(std::span<const std::byte> b,size_t p) {
  if(p>b.size() || b.size()-p<4)throw std::invalid_argument("Truncated PC model package u32");
  return uint32_t(std::to_integer<uint8_t>(b[p])) |
      (uint32_t(std::to_integer<uint8_t>(b[p+1]))<<8) |
      (uint32_t(std::to_integer<uint8_t>(b[p+2]))<<16) |
      (uint32_t(std::to_integer<uint8_t>(b[p+3]))<<24);
}
uint64_t U64(std::span<const std::byte> b,size_t p) {
  if(p>b.size() || b.size()-p<8)throw std::invalid_argument("Truncated PC model package u64");
  return uint64_t(U32(b,p))|(uint64_t(U32(b,p+4))<<32);
}
void Need(std::span<const std::byte> b,size_t& p,size_t count) {
  if(p>b.size() || count>b.size()-p)
    throw std::invalid_argument("PC model package payload range overflow");
}
std::string Name(std::span<const std::byte> b,size_t& p,uint32_t count,uint32_t maximum) {
  if(!count || count>maximum)throw std::invalid_argument("Invalid PC package resource-name length");
  Need(b,p,count);
  std::string out;out.reserve(count);
  for(uint32_t i=0;i<count;++i) {
    const auto c=std::to_integer<uint8_t>(b[p+i]);
    if(c<0x20u || c>0x7eu || c=='/' || c=='\\')
      throw std::invalid_argument("Invalid byte in PC package resource name");
    out.push_back(static_cast<char>(c));
  }
  p+=count;
  return out;
}
std::vector<std::byte> ReadBytes(std::ifstream& file,uint64_t offset,uint64_t count) {
  if(count>kMaxPackagePayload || count>SIZE_MAX ||
     offset>uint64_t(std::numeric_limits<std::streamoff>::max()))
    throw std::invalid_argument("PC model package payload exceeds addressable bounds");
  std::vector<std::byte> bytes(static_cast<size_t>(count));
  file.clear();
  file.seekg(static_cast<std::streamoff>(offset),std::ios::beg);
  if(!file)throw std::runtime_error("Cannot seek in native PC model package");
  file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
  if(!file || static_cast<size_t>(file.gcount())!=bytes.size())
    throw std::runtime_error("Short read from native PC model package");
  return bytes;
}
model::LoadedNativeGeometry DecodePayload(std::span<const std::byte> b,uint32_t expected_hash) {
  constexpr size_t kHeader=64;
  if(b.size()<kHeader || !std::equal(kPayloadMagic.begin(),kPayloadMagic.end(),b.begin()))
    throw std::invalid_argument("Invalid native PC model payload magic");
  if(U32(b,8)!=1u || U32(b,12)!=kHeader || U32(b,16)!=expected_hash)
    throw std::invalid_argument("Native PC model payload version/hash mismatch");
  const uint32_t flags=U32(b,20),kind=U32(b,24),surfaces=U32(b,28),
      meshes=U32(b,32),model_name_len=U32(b,36),first_surface_len=U32(b,40);
  const uint32_t reserved=U32(b,44);
  const uint64_t source_size=U64(b,48),surface_data_offset=U64(b,56);
  if((flags&~1u) || kind>3u || surfaces>kMaxSurfaces ||
     !meshes || meshes>kMaxMeshes || !model_name_len || model_name_len>128u ||
     first_surface_len>256u || reserved || source_size<16u ||
     source_size>kMaxSourceModelBytes || surface_data_offset>source_size ||
     (surfaces==0u)!=(first_surface_len==0u))
    throw std::invalid_argument("Invalid native PC model identity or counts");
  size_t p=kHeader;
  model::LoadedNativeGeometry result;
  result.model.original_resource_hash=expected_hash;
  result.model.source.platform=model::Platform::Xbox360; // source provenance, not runtime format
  result.model.source.model_kind=static_cast<uint8_t>(kind);
  result.model.source.surface_records=surfaces;
  result.model.source.model_name=Name(b,p,model_name_len,128u);
  if(first_surface_len)
    result.model.source.first_surface_name=Name(b,p,first_surface_len,256u);
  result.model.source.surface_data_offset=static_cast<size_t>(surface_data_offset);
  result.model.name_hash_matches=(flags&1u)!=0;
  result.model.original_source_size=static_cast<size_t>(source_size);
  result.model.native_pc_package_payload=true;
  result.original_surfaces.reserve(surfaces);
  size_t total_refs=0;
  for(uint32_t i=0;i<surfaces;++i) {
    Need(b,p,24u);
    model::SurfaceMaterials surface;
    surface.ordinal=U32(b,p);
    surface.material_flags=U32(b,p+4);
    const uint64_t material_offset=U64(b,p+8);
    const uint32_t name_len=U32(b,p+16),ref_count=U32(b,p+20);
    p+=24u;
    if(surface.ordinal!=i || material_offset>=source_size ||
       material_offset>SIZE_MAX || ref_count>kMaxTextureReferences-total_refs)
      throw std::invalid_argument("Invalid native PC surface record");
    surface.material_data_offset=static_cast<size_t>(material_offset);
    surface.original_material_name=Name(b,p,name_len,256u);
    surface.indexed_texture_references.reserve(ref_count);
    total_refs+=ref_count;
    for(uint32_t j=0;j<ref_count;++j) {
      Need(b,p,24u);
      const uint32_t hash=U32(b,p),slot=U32(b,p+4),resource_hash=U32(b,p+8),
          offset=U32(b,p+12),size=U32(b,p+16),reserved_resource=U32(b,p+20);
      p+=24u;
      if(!hash || hash!=resource_hash || !size || reserved_resource)
        throw std::invalid_argument("Invalid native PC texture candidate provenance");
      surface.indexed_texture_references.push_back(
          {hash,slot,{resource_hash,offset,size,reserved_resource}});
    }
    result.original_surfaces.push_back(std::move(surface));
  }
  if(surfaces && result.original_surfaces.front().original_material_name!=
       result.model.source.first_surface_name)
    throw std::invalid_argument("Native PC package first-surface identity mismatch");
  result.decoded_meshes.reserve(meshes);
  for(uint32_t i=0;i<meshes;++i) {
    Need(b,p,44u);
    model::NativeIndexedMesh mesh;
    const uint64_t source_header_offset=U64(b,p);
    const uint64_t source_indices_offset=U64(b,p+8);
    const uint64_t source_vertices_offset=U64(b,p+16);
    if(source_header_offset>SIZE_MAX || source_indices_offset>SIZE_MAX ||
       source_vertices_offset>SIZE_MAX)
      throw std::invalid_argument("Native PC mesh provenance offset overflow");
    mesh.source_header_offset=static_cast<size_t>(source_header_offset);
    mesh.source_indices_offset=static_cast<size_t>(source_indices_offset);
    mesh.source_vertices_offset=static_cast<size_t>(source_vertices_offset);
    mesh.original_vertex_stride=U32(b,p+24);
    const uint32_t source_attribute_count=U32(b,p+28);
    const uint32_t vertex_count=U32(b,p+32),index_count=U32(b,p+36),
        attribute_count=U32(b,p+40);
    p+=44u;
    if(mesh.source_indices_offset<mesh.source_header_offset ||
       mesh.source_vertices_offset<mesh.source_indices_offset ||
       mesh.source_header_offset>source_size ||
       mesh.source_indices_offset>source_size ||
       mesh.source_vertices_offset>source_size ||
       mesh.original_vertex_stride<12u || mesh.original_vertex_stride>192u ||
       mesh.original_vertex_stride%4u || source_attribute_count>16u ||
       vertex_count<3u || vertex_count>UINT16_MAX ||
       index_count<3u || index_count>UINT16_MAX || index_count%3u ||
       !attribute_count || attribute_count>kMaxAttributeSlots)
      throw std::invalid_argument("Invalid native PC mesh directory");
    mesh.native_pc_package_payload=true;
    mesh.source_attribute_declaration_count=source_attribute_count;
    mesh.positions.reserve(vertex_count);
    Need(b,p,size_t(vertex_count)*12u);
    for(uint32_t v=0;v<vertex_count;++v) {
      const float x=std::bit_cast<float>(U32(b,p));
      const float y=std::bit_cast<float>(U32(b,p+4));
      const float z=std::bit_cast<float>(U32(b,p+8));
      p+=12u;
      if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||
         std::abs(x)>1e6f||std::abs(y)>1e6f||std::abs(z)>1e6f)
        throw std::invalid_argument("Invalid native PC position");
      mesh.positions.push_back({x,y,z});
    }
    mesh.triangle_list_indices.reserve(index_count);
    Need(b,p,size_t(index_count)*4u);
    for(uint32_t j=0;j<index_count;++j) {
      const uint32_t index=U32(b,p);p+=4u;
      if(index>=vertex_count)throw std::invalid_argument("Native PC index outside vertex buffer");
      mesh.triangle_list_indices.push_back(index);
    }
    mesh.host_attributes.reserve(attribute_count);
    for(uint32_t a=0;a<attribute_count;++a) {
      Need(b,p,8u);
      model::NativeHostVertexAttribute attribute;
      attribute.components=std::to_integer<uint8_t>(b[p]);
      const uint8_t attr_flags=std::to_integer<uint8_t>(b[p+1]);
      const uint32_t reserved_attr=uint32_t(std::to_integer<uint8_t>(b[p+2]))|
          (uint32_t(std::to_integer<uint8_t>(b[p+3]))<<8);
      const uint32_t value_count=U32(b,p+4);
      p+=8u;
      if(!attribute.components || attribute.components>4u ||
         (attr_flags&~3u) || reserved_attr || value_count!=vertex_count)
        throw std::invalid_argument("Invalid native PC attribute header");
      attribute.integer=(attr_flags&1u)!=0;
      attribute.vertex_ordinal=(attr_flags&2u)!=0;
      if(attribute.vertex_ordinal && (attribute.integer || attribute.components!=1u))
        throw std::invalid_argument("Invalid native PC vertex ordinal lane");
      if(attribute.integer) {
        attribute.integer_values.reserve(vertex_count);
        Need(b,p,size_t(vertex_count)*16u);
        for(uint32_t v=0;v<vertex_count;++v) {
          std::array<uint32_t,4> lanes{};
          for(uint32_t c=0;c<4;++c) {
            lanes[c]=U32(b,p);p+=4u;
            if(lanes[c]>255u)throw std::invalid_argument("Native PC byte-index lane overflow");
          }
          attribute.integer_values.push_back(lanes);
        }
      } else {
        attribute.float_values.reserve(vertex_count);
        Need(b,p,size_t(vertex_count)*16u);
        for(uint32_t v=0;v<vertex_count;++v) {
          std::array<float,4> lanes{};
          for(uint32_t c=0;c<4;++c) {lanes[c]=std::bit_cast<float>(U32(b,p));p+=4u;}
          attribute.float_values.push_back(lanes);
        }
      }
      mesh.host_attributes.push_back(std::move(attribute));
    }
    result.decoded_meshes.push_back(std::move(mesh));
  }
  if(p!=b.size())throw std::invalid_argument("Trailing data in native PC model payload");
  return result;
}
}
NativePcPackageModelSource::NativePcPackageModelSource(
    const std::filesystem::path& package) : package_(package) {
  if(package_.empty() || !std::filesystem::is_regular_file(package_))
    throw std::invalid_argument("Native PC model package is missing");
  std::error_code ec;
  file_size_=std::filesystem::file_size(package_,ec);
  if(ec || file_size_<kNativePcModelPackageHeaderBytes)
    throw std::invalid_argument("Native PC model package header is unavailable");
  std::ifstream file(package_,std::ios::binary);
  if(!file)throw std::runtime_error("Cannot open native PC model package");
  const auto header=ReadBytes(file,0,kNativePcModelPackageHeaderBytes);
  if(!std::equal(kPackageMagic.begin(),kPackageMagic.end(),header.begin()) ||
     U32(header,8)!=kNativePcModelPackageVersion ||
     U32(header,12)!=kNativePcModelPackageHeaderBytes)
    throw std::invalid_argument("Native PC model package magic/version mismatch");
  const uint32_t count=U32(header,16),entry_size=U32(header,20),
      directory_crc=U32(header,24),reserved=U32(header,28);
  if(!count || count>kMaxModels ||
     entry_size!=kNativePcModelPackageDirectoryEntryBytes || reserved)
    throw std::invalid_argument("Native PC model package directory header invalid");
  const uint64_t directory_bytes=uint64_t(count)*entry_size;
  const uint64_t data_start=uint64_t(kNativePcModelPackageHeaderBytes)+directory_bytes;
  if(data_start>file_size_ || data_start>SIZE_MAX)
    throw std::invalid_argument("Native PC model package directory exceeds file");
  const auto directory=ReadBytes(file,kNativePcModelPackageHeaderBytes,directory_bytes);
  if(BufferCrc32(directory)!=directory_crc)
    throw std::invalid_argument("Native PC model package directory CRC mismatch");
  entries_.reserve(count);
  uint64_t previous_end=data_start;
  uint32_t previous_hash=0;
  for(uint32_t i=0;i<count;++i) {
    const size_t p=size_t(i)*entry_size;
    Entry entry{U32(directory,p),U32(directory,p+4),U64(directory,p+8),U64(directory,p+16)};
    if(!entry.hash || (i && entry.hash<=previous_hash) ||
       entry.offset<previous_end || !entry.size || entry.size>kMaxPackagePayload ||
       entry.offset>file_size_ || entry.size>file_size_-entry.offset ||
       entry.offset+entry.size>uint64_t(std::numeric_limits<std::streamoff>::max()))
      throw std::invalid_argument("Native PC model package entry range/order invalid");
    entries_.push_back(entry);
    previous_hash=entry.hash;
    previous_end=entry.offset+entry.size;
  }
  if(previous_end!=file_size_)
    throw std::invalid_argument("Trailing or unindexed bytes in native PC model package");
}
std::vector<NativePcSurfaceTextureReference>
NativePcPackageModelSource::ReadSurfaceTextureReferences() const {
  std::ifstream file(package_,std::ios::binary);
  if(!file)throw std::runtime_error("Cannot open native PC model package for material index");
  std::vector<NativePcSurfaceTextureReference> result;
  for(const Entry& entry:entries_) {
    const auto payload=ReadBytes(file,entry.offset,entry.size);
    if(BufferCrc32(payload)!=entry.payload_crc32)
      throw std::invalid_argument("Native PC model payload CRC mismatch while reading material index");
    const std::span<const std::byte> bytes(payload);
    constexpr size_t kHeader=64u;
    if(bytes.size()<kHeader ||
       !std::equal(kPayloadMagic.begin(),kPayloadMagic.end(),bytes.begin()) ||
       U32(bytes,8)!=1u || U32(bytes,12)!=kHeader ||
       U32(bytes,16)!=entry.hash)
      throw std::invalid_argument("Native PC model payload identity mismatch in material index");
    const uint32_t flags=U32(bytes,20),kind=U32(bytes,24),surfaces=U32(bytes,28),
        meshes=U32(bytes,32),model_name_len=U32(bytes,36),
        first_surface_len=U32(bytes,40),reserved=U32(bytes,44);
    const uint64_t source_size=U64(bytes,48),surface_data_offset=U64(bytes,56);
    if((flags&~1u) || kind>3u || surfaces>kMaxSurfaces ||
       !meshes || meshes>kMaxMeshes || !model_name_len || model_name_len>128u ||
       first_surface_len>256u || reserved || source_size<16u ||
       source_size>kMaxSourceModelBytes || surface_data_offset>source_size ||
       (surfaces==0u)!=(first_surface_len==0u))
      throw std::invalid_argument("Invalid native PC model metadata in material index");

    size_t cursor=kHeader;
    (void)Name(bytes,cursor,model_name_len,128u);
    const std::string first_surface=first_surface_len
        ?Name(bytes,cursor,first_surface_len,256u):std::string{};
    size_t total_refs=0u;
    for(uint32_t surface_index=0;surface_index<surfaces;++surface_index) {
      Need(bytes,cursor,24u);
      const uint32_t ordinal=U32(bytes,cursor);
      const uint64_t material_offset=U64(bytes,cursor+8u);
      const uint32_t name_len=U32(bytes,cursor+16u);
      const uint32_t ref_count=U32(bytes,cursor+20u);
      cursor+=24u;
      if(ordinal!=surface_index || material_offset>=source_size ||
         material_offset>SIZE_MAX || ref_count>kMaxTextureReferences-total_refs)
        throw std::invalid_argument("Invalid native PC surface metadata in material index");
      const std::string material_name=Name(bytes,cursor,name_len,256u);
      if(surface_index==0u && material_name!=first_surface)
        throw std::invalid_argument("Native PC first-surface identity mismatch in material index");
      total_refs+=ref_count;
      if(ref_count==0u)result.push_back({entry.hash,ordinal,0u});
      Need(bytes,cursor,size_t(ref_count)*24u);
      for(uint32_t ref_index=0;ref_index<ref_count;++ref_index) {
        const uint32_t hash=U32(bytes,cursor);
        const uint32_t resource_hash=U32(bytes,cursor+8u);
        const uint32_t resource_size=U32(bytes,cursor+16u);
        const uint32_t resource_reserved=U32(bytes,cursor+20u);
        if(!hash || hash!=resource_hash || !resource_size || resource_reserved)
          throw std::invalid_argument("Invalid native PC texture provenance in material index");
        result.push_back({entry.hash,ordinal,hash});
        cursor+=24u;
      }
    }
    // Meshes and decoded attributes follow the surface section. Their full
    // structural validation remains in Load(); this scan relies on the
    // already verified per-entry CRC and stops after the complete directory.
  }
  return result;
}

std::optional<model::LoadedNativeGeometry>
NativePcPackageModelSource::Load(uint32_t original_hash) {
  const auto it=std::lower_bound(entries_.begin(),entries_.end(),original_hash,
      [](const Entry& entry,uint32_t hash){return entry.hash<hash;});
  if(it==entries_.end() || it->hash!=original_hash)return std::nullopt;
  std::ifstream file(package_,std::ios::binary);
  if(!file)throw std::runtime_error("Cannot reopen native PC model package");
  const auto payload=ReadBytes(file,it->offset,it->size);
  if(BufferCrc32(payload)!=it->payload_crc32)
    throw std::invalid_argument("Native PC model payload CRC mismatch");
  return DecodePayload(payload,original_hash);
}
} // namespace hulk::eor::world
