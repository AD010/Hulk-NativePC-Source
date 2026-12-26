#include "eor_native_pc_package.h"
#include "eor_native_pc_texture_package.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
uint32_t ReadU32(const std::byte* p) noexcept {
    return uint32_t(std::to_integer<uint8_t>(p[0])) |
        (uint32_t(std::to_integer<uint8_t>(p[1]))<<8u) |
        (uint32_t(std::to_integer<uint8_t>(p[2]))<<16u) |
        (uint32_t(std::to_integer<uint8_t>(p[3]))<<24u);
}

std::vector<uint32_t> ReadPackageHashes(
    const std::filesystem::path& path,std::string_view expected_magic) {
    if(expected_magic.size()!=8u)
        throw std::invalid_argument("NativePC package magic must be eight bytes");
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error("Cannot open NativePC package directory");
    const auto end=file.tellg();
    if(end<32)throw std::invalid_argument("NativePC package is shorter than its header");
    file.seekg(0);
    std::array<std::byte,32> header{};
    file.read(reinterpret_cast<char*>(header.data()),header.size());
    if(!file)throw std::runtime_error("Cannot read NativePC package header");
    for(std::size_t i=0;i<8u;++i)
        if(std::to_integer<char>(header[i])!=expected_magic[i])
            throw std::invalid_argument("NativePC package magic mismatch");
    if(ReadU32(header.data()+8u)!=1u ||
       ReadU32(header.data()+12u)!=32u ||
       ReadU32(header.data()+20u)!=24u ||
       ReadU32(header.data()+28u)!=0u)
        throw std::invalid_argument("NativePC package header version/layout mismatch");
    const uint32_t count=ReadU32(header.data()+16u);
    if(!count || count>16384u)
        throw std::invalid_argument("NativePC package directory count is invalid");
    const uint64_t directory_bytes=uint64_t(count)*24u;
    if(32u+directory_bytes>static_cast<uint64_t>(end))
        throw std::invalid_argument("NativePC package directory exceeds file");
    std::vector<uint32_t> hashes;
    hashes.reserve(count);
    uint32_t previous=0u;
    for(uint32_t i=0;i<count;++i) {
        std::array<std::byte,4> entry_hash{};
        const auto offset=static_cast<std::streamoff>(32u+uint64_t(i)*24u);
        file.seekg(offset);
        file.read(reinterpret_cast<char*>(entry_hash.data()),entry_hash.size());
        if(!file)throw std::runtime_error("Cannot read NativePC package directory hash");
        const uint32_t hash=ReadU32(entry_hash.data());
        if(!hash || (i && hash<=previous))
            throw std::invalid_argument("NativePC package hashes are not strictly sorted");
        hashes.push_back(hash);
        previous=hash;
    }
    return hashes;
}
}

int main(int argc,char** argv) {
    try {
        if(argc!=3) {
            std::cerr<<"Usage: hulk_verify_native_pc_packages MODELS.HPK TEXTURES.HPK\n";
            return 2;
        }
        const std::filesystem::path models_path(argv[1]);
        const std::filesystem::path textures_path(argv[2]);

        // Constructors verify package magic, version, directory CRC, offsets,
        // ordering, and whole-file coverage before any payload is accepted.
        hulk::eor::world::NativePcPackageModelSource models(models_path);
        hulk::eor::textures::NativePcTexturePackage textures(textures_path);
        const auto model_hashes=ReadPackageHashes(models_path,"HULKMPK1");
        const auto texture_hashes=ReadPackageHashes(textures_path,"HULKTPK1");
        if(model_hashes.size()!=models.IndexedModelCount() ||
           texture_hashes.size()!=textures.IndexedTextureCount())
            throw std::logic_error("Package directory count changed after authentication");

        uint64_t surface_count=0u,mesh_count=0u,vertex_count=0u,index_count=0u;
        uint64_t attribute_count=0u,texture_candidate_count=0u;
        for(const uint32_t hash:model_hashes) {
            auto loaded=models.Load(hash);
            if(!loaded || !loaded->model.native_pc_package_payload ||
               loaded->model.original_resource_hash!=hash ||
               !loaded->model.bytes.empty() || loaded->decoded_meshes.empty())
                throw std::invalid_argument("NativePC model payload identity/geometry validation failed");
            surface_count+=loaded->original_surfaces.size();
            for(const auto& surface:loaded->original_surfaces)
                texture_candidate_count+=surface.indexed_texture_references.size();
            mesh_count+=loaded->decoded_meshes.size();
            for(const auto& mesh:loaded->decoded_meshes) {
                if(!mesh.native_pc_package_payload ||
                   mesh.original_vertex_stream.size()!=0u)
                    throw std::invalid_argument("NativePC mesh payload still contains an original Xbox vertex stream");
                vertex_count+=mesh.positions.size();
                index_count+=mesh.triangle_list_indices.size();
                attribute_count+=mesh.host_attributes.size();
            }
        }

        const auto refs=models.ReadSurfaceTextureReferences();
        uint64_t missing_texture_candidates=0u,zero_hash_candidates=0u;
        for(const auto& ref:refs) {
            if(!ref.texture_hash) {
                ++zero_hash_candidates;
                continue;
            }
            if(!textures.Contains(ref.texture_hash))++missing_texture_candidates;
        }

        uint64_t dds_bytes=0u,subresource_count=0u;
        for(const uint32_t hash:texture_hashes) {
            auto image=textures.Load(hash);
            if(!image || image->hash!=hash || image->bytes.empty() ||
               !image->width || !image->height || image->subresources.empty())
                throw std::invalid_argument("NativePC DDS texture failed payload decoding");
            dds_bytes+=image->bytes.size();
            subresource_count+=image->subresources.size();
        }

        std::cout
            <<"{\"status\":\"PASS\","
            <<"\"models\":"<<model_hashes.size()<<","
            <<"\"surfaces\":"<<surface_count<<","
            <<"\"meshes\":"<<mesh_count<<","
            <<"\"vertices\":"<<vertex_count<<","
            <<"\"indices\":"<<index_count<<","
            <<"\"host_attributes\":"<<attribute_count<<","
            <<"\"texture_candidates\":"<<texture_candidate_count<<","
            <<"\"texture_index_records\":"<<texture_hashes.size()<<","
            <<"\"dds_payload_bytes\":"<<dds_bytes<<","
            <<"\"dds_subresources\":"<<subresource_count<<","
            <<"\"missing_texture_candidates\":"<<missing_texture_candidates<<","
            <<"\"empty_surface_candidates\":"<<zero_hash_candidates
            <<"}\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"NativePC package verification failed: "<<error.what()<<'\n';
        return 1;
    }
}
