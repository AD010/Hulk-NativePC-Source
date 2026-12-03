#include "eor_native_mesh_geometry.h"
#include "eor_model_binary.h"
#include "eor_model_surfaces.h"
#include "eor_native_attributes.h"
#include "native_sha256.h"
#include <optional>
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace hulk::eor::model {
namespace {
using binary::B;
using binary::BE32;
uint32_t BE24(std::span<const std::byte>d,size_t i) noexcept {
 return (uint32_t(B(d,i))<<16)|(uint32_t(B(d,i+1))<<8)|B(d,i+2);
}
uint32_t BE16(std::span<const std::byte>d,size_t i) noexcept {
 return (uint32_t(B(d,i))<<8)|B(d,i+1);
}
float BEFloat(std::span<const std::byte>d,size_t i) noexcept {
 return std::bit_cast<float>(BE32(d,i));
}
std::optional<NativeIndexedMesh> DecodeMesh(std::span<const std::byte> data,size_t at) {
  if(at>data.size() || data.size()-at<15)return {};
  const uint32_t attributes=B(data,at+5),stride=B(data,at+6);
  if(attributes<1 || attributes>16 || stride<12 || stride>192 ||
     stride%4 || B(data,at+7)!=0) return {};
  const size_t counts=at+8+size_t(attributes)*4;
  if(counts>data.size() || data.size()-counts<7) return {};
  const uint32_t indexCount=BE24(data,counts),vertexCount=BE32(data,counts+3);
  if(indexCount<3 || indexCount>65535 || indexCount%3 ||
     vertexCount<3 || vertexCount>65535 ||
     indexCount>vertexCount*64u || indexCount<vertexCount/2u) return {};
  const size_t ib=counts+7;
  if(indexCount>(data.size()-ib)/2) return {};
  const size_t vb=ib+2*size_t(indexCount);
  if(vertexCount>(data.size()-vb)/stride) return {};
  const size_t end=vb+size_t(vertexCount)*stride;
  NativeIndexedMesh mesh;
  mesh.source_header_offset=at;
  mesh.source_indices_offset=ib;
  mesh.source_vertices_offset=vb;
  mesh.original_vertex_stride=stride;
  mesh.original_attribute_count=attributes;
  mesh.original_attribute_declarations.reserve(attributes);
  for(size_t j=0;j<attributes;++j) {
   std::array<std::byte,4> raw{};
   for(size_t k=0;k<4;++k)raw[k]=data[at+8+4*j+k];
   mesh.original_attribute_declarations.push_back(raw);
  }
  mesh.triangle_list_indices.reserve(indexCount);
  uint32_t maximum=0;
  bool invalid=false;
  for(size_t i=0;i<indexCount;++i) {
   const uint32_t index=BE16(data,ib+i*2);
   if(index>=vertexCount) {invalid=true;break;}
   maximum=std::max(maximum,index);
   mesh.triangle_list_indices.push_back(index);
  }
  // The recorded vertex range ends at the highest referenced index.
  if(invalid || maximum!=vertexCount-1u) return {};
  mesh.positions.reserve(vertexCount);
  for(size_t i=0;i<vertexCount;++i) {
   const size_t p=vb+i*stride;
   const float x=BEFloat(data,p),y=BEFloat(data,p+4),z=BEFloat(data,p+8);
   if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||
      std::abs(x)>1e6f||std::abs(y)>1e6f||std::abs(z)>1e6f) {
    invalid=true;break;
   }
   mesh.positions.push_back(NativePosition{x,y,z});
  }
  if(invalid) return {};
  mesh.original_vertex_stream.assign(data.begin()+vb,data.begin()+end);
  return mesh;
}
// Archive records with a varying mesh prefix need stronger evidence than
// the old static prefix: known declaration, finite lanes and a complete
// original vertex ordinal stream. These checks establish geometry only.
bool HasOriginalMeshWindow(const NativeIndexedMesh& mesh) {
  try {
    const auto layouts=DecodeOriginalXboxAttributeLayouts(mesh);
    if(layouts.empty() || layouts.size()+1u!=mesh.original_attribute_count ||
       layouts.back().components!=1u || layouts.back().encoding!=AttributeEncoding::BigFloat32)
      return false;
    for(const auto& layout:layouts) {
      if(layout.encoding!=AttributeEncoding::BigFloat16)continue;
      for(size_t v=0;v<mesh.positions.size();++v) {
        const size_t at=v*mesh.original_vertex_stride+layout.original_byte_offset;
        for(uint8_t c=0;c<layout.components;++c)
          if((BE16(mesh.original_vertex_stream,at+2u*c)&0x7c00u)==0x7c00u)return false;
      }
    }
    return true;
  } catch(const std::invalid_argument&) {
    return false;
  }
}
// The USA frontend group has one count and a table of 16-bit entries
// after each vertex stream. Its record prefixes differ from static models.
std::vector<NativeIndexedMesh> DecodeUsaFrontend(std::span<const std::byte> data) {
  constexpr std::array<uint8_t,32> digest{
      0x76,0xbc,0x58,0xd6,0xcd,0x9f,0xdb,0xfe,0x51,0xaf,0x7a,0x04,0xca,0xb2,0x6d,0x31,
      0xf1,0xa4,0x47,0xf5,0xf7,0xe2,0xd5,0xa3,0x9e,0x9e,0x44,0x7f,0x9b,0x5a,0x18,0x78};
  if(crypto::Sha256({reinterpret_cast<const uint8_t*>(data.data()),data.size()})!=digest)return {};
  constexpr size_t first=472; // last byte of the verified BE32 group count
  const auto count=BE32(data,first-3);
  if(count!=7u)return {};
  std::vector<NativeIndexedMesh> meshes;
  size_t at=first;
  for(uint32_t i=0;i<count;++i) {
    auto mesh=DecodeMesh(data,at);
    if(!mesh)return {};
    const size_t table=mesh->source_vertices_offset+mesh->original_vertex_stream.size();
    if(data.size()-table<2)return {};
    const size_t entries=BE16(data,table);
    if(entries>(data.size()-table-2)/2)return {};
    if(i+1<count) {
      const size_t next=table+2+2*entries;
      if(data.size()-next<4)return {};
      at=next+3;
    }
    meshes.push_back(std::move(*mesh));
  }
  return meshes;
}
} // namespace
std::vector<NativeIndexedMesh> DecodeNativeXboxIndexedMeshes(std::span<const std::byte> data) {
  const auto id=Inspect(data);
  if(id.platform!=Platform::Xbox360)
    throw std::invalid_argument("PC D3D9 model uses a different geometry format");
  // This frontend record uses a different mesh directory. A truncated
  // or expanded copy must not fall through to the static-model scanner
  // and accidentally admit a partial seven-mesh character.
  if(id.model_name=="hulk_front-end_model") {
    if(data.size()!=313229u)return {};
    return DecodeUsaFrontend(data);
  }
  std::vector<NativeIndexedMesh> result;
  const auto material_end=OriginalXboxMaterialDirectoryEnd(data,id);
  for(size_t at=material_end.value_or(0);at+15<data.size();) {
    const bool legacy=B(data,at)==1u && BE32(data,at+1)==0u;
    const bool declared=material_end && B(data,at+8)==2u &&
        BE32(data,at+8)==0x0200000cu && BE32(data,at+1)<id.surface_records;
    if(legacy || declared) {
      if(auto mesh=DecodeMesh(data,at); mesh && (legacy || HasOriginalMeshWindow(*mesh))) {
        at=mesh->source_vertices_offset+mesh->original_vertex_stream.size();
        result.push_back(std::move(*mesh));
        continue;
      }
    }
    ++at;
  }
  return result;
}
} // namespace hulk::eor::model
