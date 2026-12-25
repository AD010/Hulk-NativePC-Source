// Offline-only converter: original Xbox IND/ARC is opened here, never
// by NativePcPackageModelSource or the normal Windows runtime.
#include "eor_native_pc_package.h"
#include "eor_original_model_assets.h"
#include "eor_native_attributes.h"
#include "eor_crc32.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace {
using namespace hulk::eor;
using namespace hulk::eor::model;
namespace fs=std::filesystem;
struct DirectoryEntry {uint32_t hash=0,crc=0;uint64_t offset=0,size=0;};
struct RemoveOnFailure {
  fs::path path;
  bool keep=false;
  ~RemoveOnFailure() {
    if(!keep) {std::error_code ignored;fs::remove(path,ignored);}
  }
};
void U32(std::vector<std::byte>& out,uint32_t v) {
  for(unsigned i=0;i<4;++i)out.push_back(std::byte((v>>(8u*i))&255u));
}
void U64(std::vector<std::byte>& out,uint64_t v) {
  U32(out,uint32_t(v));U32(out,uint32_t(v>>32));
}
void Bytes(std::vector<std::byte>& out,std::string_view s) {
  for(const char c:s)out.push_back(std::byte(static_cast<uint8_t>(c)));
}
std::string Hex(uint32_t value) {
  std::ostringstream out;out<<std::hex<<std::uppercase<<std::setw(8)<<std::setfill('0')<<value;
  return out.str();
}
bool SafeName(std::string_view value,size_t maximum,bool allow_empty=false) {
  if((value.empty()&&!allow_empty) || value.size()>maximum)return false;
  for(const unsigned char c:value)
    if(c<0x20u || c>0x7eu || c=='/' || c=='\\')return false;
  return true;
}
std::string Csv(std::string_view value) {
  std::string out="\"";
  for(char ch:value) {
    if(ch=='"')out+="\"\"";
    else if(ch=='\r'||ch=='\n')out+=' ';
    else out+=ch;
  }
  return out+'\"';
}
bool IsBlendIndices(const NativeIndexedMesh& mesh,const VerifiedAttributeLayout& layout) {
  uint32_t offset=0;
  for(const auto& entry:mesh.original_attribute_declarations) {
    const uint32_t type=std::to_integer<uint32_t>(entry[0]);
    const uint32_t usage=std::to_integer<uint32_t>(entry[1]);
    const uint32_t end=std::to_integer<uint32_t>(entry[3]);
    const bool found=offset==layout.original_byte_offset && type==0x11u &&
        usage==2u && std::to_integer<uint32_t>(entry[2])==0u &&
        end==offset+4u && layout.components==4u &&
        layout.encoding==AttributeEncoding::XdkBlendIndicesUInt8x4;
    if(found)return true;
    offset=end;
  }
  return false;
}
bool IsVertexOrdinal(const NativeIndexedMesh& mesh,
    std::span<const VerifiedAttributeLayout> layouts,size_t index) {
  if(layouts.size()+1u!=mesh.original_attribute_declarations.size() ||
     index+1u!=layouts.size())return false;
  const auto& layout=layouts[index];
  return layout.encoding==AttributeEncoding::BigFloat32 &&
      layout.components==1u &&
      layout.original_byte_offset==mesh.original_vertex_stride-4u;
}
void NormalizeMesh(NativeIndexedMesh& mesh) {
  const auto layouts=DecodeOriginalXboxAttributeLayouts(mesh);
  if(layouts.empty() || layouts.size()>15u)
    throw std::invalid_argument("No complete source-proven vertex layout for model mesh");
  mesh.host_attributes.clear();
  mesh.host_attributes.reserve(layouts.size());
  for(size_t i=0;i<layouts.size();++i) {
    const auto& layout=layouts[i];
    const auto decoded=DecodeOriginalXboxArchiveAttribute(mesh,layout);
    if(decoded.size()!=mesh.positions.size())
      throw std::invalid_argument("Source attribute vertex count differs from geometry");
    NativeHostVertexAttribute host;
    host.components=layout.components;
    host.integer=IsBlendIndices(mesh,layout);
    host.vertex_ordinal=IsVertexOrdinal(mesh,layouts,i);
    if(host.integer) {
      host.integer_values.reserve(decoded.size());
      for(const auto& vertex:decoded) {
        std::array<uint32_t,4> lanes{};
        for(size_t c=0;c<4;++c) {
          const float value=vertex[c];
          if(!std::isfinite(value) || value<0.f || value>255.f ||
             std::floor(value)!=value)
            throw std::invalid_argument("Source BLENDINDICES lane is not an exact uint8");
          lanes[c]=static_cast<uint32_t>(value);
        }
        host.integer_values.push_back(lanes);
      }
    } else {
      host.float_values=decoded; // preserve exact host IEEE values
    }
    mesh.host_attributes.push_back(std::move(host));
  }
  mesh.source_attribute_declaration_count=mesh.original_attribute_count;
  // No original Xbox vertex declaration or packed vertex stream is written
  // into the runtime package after the offline source-proven decode.
  mesh.native_pc_package_payload=true;
  mesh.original_attribute_count=0;
  mesh.original_attribute_declarations.clear();
  mesh.original_vertex_stream.clear();
}
std::vector<std::byte> Encode(const LoadedNativeGeometry& model) {
  constexpr uint32_t kPayloadHeader=64;
  if(!model.model.original_resource_hash || model.model.source.platform!=Platform::Xbox360 ||
     !SafeName(model.model.source.model_name,128u) ||
     !SafeName(model.model.source.first_surface_name,256u,true) ||
     model.model.bytes.size() || !model.model.native_pc_package_payload ||
     !model.model.original_source_size || model.model.original_source_size>(32u<<20) ||
     model.model.source.surface_data_offset>model.model.original_source_size ||
     model.model.source.model_kind>3u ||
     model.original_surfaces.size()!=model.model.source.surface_records ||
     model.decoded_meshes.empty() || model.original_surfaces.size()>1024u ||
     model.decoded_meshes.size()>4096u ||
     (model.original_surfaces.empty() != model.model.source.first_surface_name.empty()) ||
     (!model.original_surfaces.empty() &&
      model.original_surfaces.front().original_material_name!=model.model.source.first_surface_name))
    throw std::invalid_argument("Incomplete normalized native PC model record");
  std::vector<std::byte> out;
  Bytes(out,"HMPAYL01");
  U32(out,1);U32(out,kPayloadHeader);U32(out,model.model.original_resource_hash);
  U32(out,model.model.name_hash_matches?1u:0u);
  U32(out,model.model.source.model_kind);
  U32(out,static_cast<uint32_t>(model.original_surfaces.size()));
  U32(out,static_cast<uint32_t>(model.decoded_meshes.size()));
  U32(out,static_cast<uint32_t>(model.model.source.model_name.size()));
  U32(out,static_cast<uint32_t>(model.model.source.first_surface_name.size()));
  U32(out,0);U64(out,model.model.original_source_size);
  U64(out,model.model.source.surface_data_offset);
  Bytes(out,model.model.source.model_name);
  Bytes(out,model.model.source.first_surface_name);
  size_t total_texture_refs=0;
  for(size_t i=0;i<model.original_surfaces.size();++i) {
    const auto& s=model.original_surfaces[i];
    if(s.ordinal!=i || s.material_data_offset>=model.model.original_source_size ||
       !SafeName(s.original_material_name,256u) ||
       s.indexed_texture_references.size()>65536u-total_texture_refs)
      throw std::invalid_argument("Invalid source material table in PC model export");
    U32(out,s.ordinal);U32(out,s.material_flags);
    U64(out,s.material_data_offset);
    U32(out,static_cast<uint32_t>(s.original_material_name.size()));
    U32(out,static_cast<uint32_t>(s.indexed_texture_references.size()));
    Bytes(out,s.original_material_name);
    total_texture_refs+=s.indexed_texture_references.size();
    for(const auto& r:s.indexed_texture_references) {
      if(!r.original_texture_hash || r.original_resource.hash!=r.original_texture_hash ||
         !r.original_resource.size || r.original_resource.reserved)
        throw std::invalid_argument("Invalid original texture candidate in PC model export");
      U32(out,r.original_texture_hash);U32(out,r.offset_from_surface_data);
      U32(out,r.original_resource.hash);U32(out,r.original_resource.offset);
      U32(out,r.original_resource.size);U32(out,r.original_resource.reserved);
    }
  }
  for(const auto& m:model.decoded_meshes) {
    if(!m.native_pc_package_payload || !m.original_vertex_stream.empty() ||
       !m.original_attribute_declarations.empty() || m.original_attribute_count ||
       m.host_attributes.empty() || m.host_attributes.size()>15u ||
       m.source_attribute_declaration_count>16u ||
       m.source_header_offset>model.model.original_source_size ||
       m.source_indices_offset>model.model.original_source_size ||
       m.source_vertices_offset>model.model.original_source_size ||
       m.positions.size()<3u || m.positions.size()>UINT16_MAX ||
       m.triangle_list_indices.size()<3u || m.triangle_list_indices.size()>UINT16_MAX ||
       m.triangle_list_indices.size()%3u)
      throw std::invalid_argument("Mesh has not been fully normalized for PC runtime");
    U64(out,m.source_header_offset);U64(out,m.source_indices_offset);
    U64(out,m.source_vertices_offset);
    U32(out,m.original_vertex_stride);U32(out,m.source_attribute_declaration_count);
    U32(out,static_cast<uint32_t>(m.positions.size()));
    U32(out,static_cast<uint32_t>(m.triangle_list_indices.size()));
    U32(out,static_cast<uint32_t>(m.host_attributes.size()));
    for(const auto& p:m.positions) {
      if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z) ||
         std::abs(p.x)>1e6f || std::abs(p.y)>1e6f || std::abs(p.z)>1e6f)
        throw std::invalid_argument("Invalid model position while exporting PC package");
      U32(out,std::bit_cast<uint32_t>(p.x));U32(out,std::bit_cast<uint32_t>(p.y));
      U32(out,std::bit_cast<uint32_t>(p.z));
    }
    for(const auto index:m.triangle_list_indices) {
      if(index>=m.positions.size())throw std::invalid_argument("Invalid model index in PC package export");
      U32(out,index);
    }
    for(const auto& a:m.host_attributes) {
      if(!a.components || a.components>4u ||
         (a.vertex_ordinal && (a.integer || a.components!=1u)) ||
         (a.integer ? (a.integer_values.size()!=m.positions.size() || !a.float_values.empty()) :
                      (a.float_values.size()!=m.positions.size() || !a.integer_values.empty())))
        throw std::invalid_argument("Malformed normalized host vertex attribute");
      out.push_back(std::byte(a.components));
      out.push_back(std::byte((a.integer?1u:0u)|(a.vertex_ordinal?2u:0u)));
      out.push_back(std::byte{0});out.push_back(std::byte{0});
      U32(out,static_cast<uint32_t>(m.positions.size()));
      if(a.integer) {
        for(const auto& lanes:a.integer_values)for(const auto value:lanes) {
          if(value>255u)throw std::invalid_argument("Host byte index exceeds source UINT8 lane");
          U32(out,value);
        }
      } else {
        for(const auto& lanes:a.float_values)for(const auto value:lanes)
          U32(out,std::bit_cast<uint32_t>(value));
      }
    }
  }
  if(out.size()>64u*1024u*1024u)
    throw std::invalid_argument("Native PC model payload exceeds 64 MiB");
  return out;
}
template<class Stream>void Write(Stream& file,std::span<const std::byte> data) {
  file.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()));
  if(!file)throw std::runtime_error("Failed writing native PC model package");
}
void WritePackage(const fs::path& temporary,const std::vector<uint32_t>& hashes,
                  std::vector<DirectoryEntry>& directory,
                  OriginalModelAssets& source,std::ofstream& report,
                  size_t& succeeded,size_t& failed) {
  constexpr uint32_t header_size=32,entry_size=24;
  const uint64_t start=header_size+uint64_t(hashes.size())*entry_size;
  std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
  if(!out)throw std::runtime_error("Cannot create native PC model package");
  std::vector<std::byte> placeholder(static_cast<size_t>(start),std::byte{0});
  Write(out,placeholder);
  directory.clear();directory.reserve(hashes.size());
  for(const uint32_t hash:hashes) {
    try {
      auto native=source.LoadNativeGeometryHash(hash);
      if(!native)throw std::runtime_error("Model hash not present in pinned USA index");
      native->model.original_source_size=native->model.bytes.size();
      native->model.native_pc_package_payload=true;
      for(auto& mesh:native->decoded_meshes)NormalizeMesh(mesh);
      // Source geometry/materials/attributes are decoded. Release original
      // archive bytes before serializing the host-only payload; retain only
      // verified identity and source-offset provenance.
      native->model.bytes.clear();
      native->model.bytes.shrink_to_fit();
      auto payload=Encode(*native);
      const auto position=out.tellp();
      if(position<0)throw std::runtime_error("Cannot query package output offset");
      const uint64_t offset=static_cast<uint64_t>(position);
      Write(out,payload);
      directory.push_back({hash,BufferCrc32(payload),offset,payload.size()});
      ++succeeded;
      report<<Hex(hash)<<",converted,"<<native->original_surfaces.size()<<','
            <<native->decoded_meshes.size()<<",\n";
    } catch(const std::exception& error) {
      ++failed;
      report<<Hex(hash)<<",failed,0,0,"<<Csv(error.what())<<"\n";
    }
    report.flush();
    if(!report)throw std::runtime_error("Cannot update native PC model export report");
  }
  out.close();
  if(!out)throw std::runtime_error("Cannot finish native PC model package payloads");
  if(failed || succeeded!=hashes.size()) {
    std::error_code ignored;fs::remove(temporary,ignored);
    return;
  }
  std::vector<std::byte> table;
  table.reserve(directory.size()*entry_size);
  for(const auto& e:directory) {
    U32(table,e.hash);U32(table,e.crc);U64(table,e.offset);U64(table,e.size);
  }
  std::vector<std::byte> header;
  Bytes(header,"HULKMPK1");U32(header,1);U32(header,header_size);
  U32(header,static_cast<uint32_t>(directory.size()));U32(header,entry_size);
  U32(header,BufferCrc32(table));U32(header,0);
  std::fstream patch(temporary,std::ios::binary|std::ios::in|std::ios::out);
  if(!patch)throw std::runtime_error("Cannot finalize native PC model package");
  patch.seekp(0);Write(patch,header);Write(patch,table);
  patch.flush();patch.close();
  if(!patch)throw std::runtime_error("Cannot commit native PC package directory");
}
template<class Char>int Run(int argc,Char** argv) {
  if(argc!=4) {
    std::cerr<<"Usage: hulk_export_native_models USA_INDEX.IND MODELS.ARC NEW_PRIVATE_OUTPUT_DIR\n";
    return 2;
  }
  const fs::path index_path(argv[1]),archive_path(argv[2]);
  const auto index=Index::LoadPinnedUsaModelArchive(index_path);
  auto hashes=std::vector<uint32_t>{};
  for(const auto& rec:index.groups().at("Models"))hashes.push_back(rec.hash);
  std::sort(hashes.begin(),hashes.end());
  if(hashes.empty() || hashes.size()>16384u ||
     std::adjacent_find(hashes.begin(),hashes.end())!=hashes.end())
    throw std::invalid_argument("Pinned USA model index is empty, oversized or duplicated");
  auto assets=OriginalModelAssets::Open(index,archive_path);
  const auto output=fs::weakly_canonical(fs::path(argv[3]));
  const fs::path source(HULK_EXPORT_SOURCE_ROOT);
  for(auto parent=output;;parent=parent.parent_path()) {
    std::error_code ec;
    if(fs::equivalent(parent,source,ec)&&!ec)
      throw std::invalid_argument("Private PC model output must be outside source checkout");
    if(parent==parent.parent_path())break;
  }
  if(!fs::create_directory(output))
    throw std::invalid_argument("Native PC model output must be a new directory");
  std::ofstream report(output/"model_export.csv",std::ios::binary);
  if(!report)throw std::runtime_error("Cannot create native PC model export report");
  report<<"hash,status,surfaces,meshes,detail\n";
  // The USA IND Models group also indexes non-rendering records (collision,
  // trigger, UI and occluder resources). Classify these from the actual parsed
  // geometry instead of fabricating empty mesh payloads or failing the full census.
  std::vector<uint32_t> geometry_hashes;
  geometry_hashes.reserve(hashes.size());
  size_t non_geometry=0,preflight_failed=0;
  for(const uint32_t hash:hashes) {
    try {
      auto native=assets.LoadNativeGeometryHash(hash);
      if(!native)throw std::runtime_error("Model hash not present in pinned USA index");
      if(native->decoded_meshes.empty()) {
        ++non_geometry;
        report<<Hex(hash)<<",no_indexed_geometry,"
              <<native->original_surfaces.size()<<",0,\"original model record has no indexed mesh geometry\"\n";
      } else {
        geometry_hashes.push_back(hash);
      }
    } catch(const std::exception& error) {
      ++preflight_failed;
      report<<Hex(hash)<<",failed,0,0,"<<Csv(error.what())<<"\n";
    }
    report.flush();
    if(!report)throw std::runtime_error("Cannot update native PC model preflight report");
  }
  if(preflight_failed || geometry_hashes.empty() ||
     geometry_hashes.size()+non_geometry!=hashes.size()) {
    report.close();
    std::cerr<<"Native PC model preflight geometry records: "<<geometry_hashes.size()
             <<"; non-geometry records: "<<non_geometry
             <<"; failed: "<<preflight_failed
             <<". No partial models.hpk was retained. See model_export.csv.\n";
    return 1;
  }
  const auto temporary=output/"models.hpk.tmp";
  RemoveOnFailure cleanup{temporary};
  std::vector<DirectoryEntry> directory;
  size_t succeeded=0,failed=0;
  WritePackage(temporary,geometry_hashes,directory,assets,report,succeeded,failed);
  report.close();
  if(!report)throw std::runtime_error("Cannot close native PC model export report");
  if(failed || succeeded!=geometry_hashes.size()) {
    std::cerr<<"Native PC models converted: "<<succeeded<<"; non-geometry records: "
             <<non_geometry<<"; failed: "<<failed
             <<". No partial models.hpk was retained. See model_export.csv.\n";
    return 1;
  }
  fs::rename(temporary,output/"models.hpk");
  cleanup.keep=true;
  std::cout<<"Native PC model geometry records converted: "<<succeeded
           <<"; non-rendering/no-indexed-geometry records: "<<non_geometry
           <<"; package: "<<(output/"models.hpk").string()<<'\n';
  return 0;
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv) {
#else
int main(int argc,char** argv) {
#endif
  try {return Run(argc,argv);}
  catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 2;}
}
