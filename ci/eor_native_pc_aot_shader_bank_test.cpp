#include "../native_port/src/eor_spirv_bank.h"
#include "../native_port/src/eor_native_pc_aot_shader_package.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <cstdio>
#include <cstdlib>

namespace {
using hulk::eor::aot::ShaderBank;
using hulk::eor::aot::Stage;
void Check(bool value,const char* message) {
    if(!value) {
        std::fprintf(stderr,"NativePC AOT shader-bank test failed: %s\n",message);
        std::abort();
    }
}
void U32(std::vector<std::uint8_t>& out,std::uint32_t v) {
    for(unsigned i=0;i<4u;++i)out.push_back(static_cast<std::uint8_t>(v>>(i*8u)));
}
void Module(std::vector<std::uint8_t>& out,std::uint8_t digest,
            std::uint32_t stage) {
    for(unsigned i=0;i<32u;++i)out.push_back(digest);
    std::vector<std::uint32_t> words{
        0x07230203u,0x00010500u,0u,16u,0u,
        0x00020011u,1u,             // OpCapability Shader
        0x0003000eu,0u,1u,          // OpMemoryModel Logical GLSL450
        0x0005000fu,stage==1u?0u:4u,1u,0x6e69616du,0u
    };
    U32(out,stage);
    U32(out,static_cast<std::uint32_t>(words.size()));
    for(auto word:words)U32(out,word);
}
std::filesystem::path WriteBank(std::uint32_t expected,std::uint32_t compiled,
                                bool duplicate,bool trailing) {
    std::vector<std::uint8_t> bytes{'H','E','O','R','S','P','V','1'};
    U32(bytes,expected);U32(bytes,compiled);
    if(compiled) {
        Module(bytes,0x11u,1u);
        if(compiled>1u)Module(bytes,duplicate?0x11u:0x22u,2u);
    }
    if(trailing)bytes.push_back(0xA5u);
    const auto path=std::filesystem::temp_directory_path()/
        ("hulk-nativepc-aot-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    std::ofstream f(path,std::ios::binary|std::ios::trunc);
    if(!f)throw std::runtime_error("Cannot create NativePC AOT test bank");
    f.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
    f.close();
    if(!f)throw std::runtime_error("Cannot write NativePC AOT test bank");
    return path;
}
template<class F>bool Reject(F&& f) {
    try {f();} catch(const std::exception&) {return true;}
    return false;
}
}
int main() {
    {
        const auto path=WriteBank(2u,2u,false,false);
        ShaderBank bank;
        bank.Load(path);
        std::filesystem::remove(path);
        Check(bank.expected()==2u && bank.size()==2u,"full fixture count");
        Check(bank.vertex_count()==1u && bank.pixel_count()==1u,"per-stage counts");
        Check(bank.HasFullArchiveCoverage(),"complete fixture coverage");
        Check(!bank.HasFullUsaArchiveCoverage(),"synthetic bank cannot claim USA production coverage");
        hulk::eor::aot::Digest vs{},ps{};
        vs.fill(0x11u);ps.fill(0x22u);
        Check(bank.Find(vs,Stage::Vertex)!=nullptr,"find exact vertex SHA/stage");
        Check(bank.Find(vs,Stage::Pixel)==nullptr,"reject same SHA with wrong stage");
        Check(bank.Find(ps,Stage::Pixel)!=nullptr,"find exact pixel SHA/stage");
        bank.Clear();
        Check(bank.size()==0u && bank.expected()==0u &&
              bank.vertex_count()==0u && bank.pixel_count()==0u,
              "clear all coverage counters");
    }
    {
        const auto path=WriteBank(3u,2u,false,false);
        ShaderBank bank;
        bank.Load(path);
        Check(bank.expected()==3u && bank.size()==2u,"partial bank can be inspected");
        Check(!bank.HasFullArchiveCoverage(),"partial coverage never reported full");
        // Keep the fixture on disk while the production package constructor
        // parses it. Otherwise this assertion would only test a missing file,
        // not the mandatory 5,194-source USA coverage gate.
        const bool rejected=Reject([&]{
            hulk::eor::world::NativePcAotShaderPackage package(path);
        });
        std::filesystem::remove(path);
        Check(rejected,
              "production NativePC AOT package rejects a real partial bank");
    }
    for(const bool duplicate:{false,true}) {
        const auto path=WriteBank(2u,2u,duplicate,true);
        ShaderBank bank;
        Check(Reject([&]{bank.Load(path);}),duplicate?
              "duplicate source SHA is rejected":"trailing bank bytes are rejected");
        std::filesystem::remove(path);
    }
    if(const char* package_dir=std::getenv("HULK_NATIVE_AOT_PACKAGE_DIR");
       package_dir && *package_dir) {
        const std::filesystem::path root(package_dir);
        hulk::eor::world::NativePcAotShaderPackage package(
            root/"hulk_shader_bank.bin",
            root/"HEORMAT2.bin",
            root/"HEORREF1.bin",
            root/"HEORSMP1.bin");
        Check(package.HasFullUsaCoverage(),"real USA package has full 5,194-source coverage");
        Check(package.ShaderCount()==5194u,"real USA SPIR-V source count");
        Check(package.VertexShaderCount()==2597u,"real USA vertex shader count");
        Check(package.PixelShaderCount()==2597u,"real USA pixel shader count");
        Check(package.EffectCount()==231u,"real USA effect count");
        Check(package.EffectPassCandidateCount()==2597u,"real USA effect pair count");
        Check(package.ReflectionShaderCount()==5194u,"real USA reflection identity count");
        Check(package.OriginalSamplerShaderCount()==5194u,"real USA sampler identity count");
        std::size_t checked_effect_passes=0u;
        package.Effects().ForEachPair([&](
            std::uint32_t effect_hash,std::uint32_t pass_index,
            const hulk::eor::aot::Digest& vertex,
            const hulk::eor::aot::Digest& pixel) {
            Check(package.HasEffectPassCandidate(effect_hash,pass_index,vertex,pixel),
                  "real USA effect/pass lookup round-trips both source shader identities");
            Check(package.FindOriginalReflection(vertex,Stage::Vertex)!=nullptr,
                  "real USA vertex reflection lookup resolves by SHA and stage");
            Check(package.FindOriginalReflection(pixel,Stage::Pixel)!=nullptr,
                  "real USA pixel reflection lookup resolves by SHA and stage");
            Check(package.FindOriginalXdkSamplerDeclarations(vertex,Stage::Vertex)!=nullptr,
                  "real USA vertex sampler lookup resolves by SHA and stage");
            Check(package.FindOriginalXdkSamplerDeclarations(pixel,Stage::Pixel)!=nullptr,
                  "real USA pixel sampler lookup resolves by SHA and stage");
            ++checked_effect_passes;
        });
        Check(checked_effect_passes==2597u,
              "all 2,597 original USA effect/pass candidates resolve by SHA and stage");
        Check(!package.HasVulkanDevice(),"offline package validation must not create a device");
        std::puts("NativePC real USA AOT/reflection/sampler package PASS");
    }
    std::puts("NativePC AOT shader bank parser PASS");
    return 0;
}
