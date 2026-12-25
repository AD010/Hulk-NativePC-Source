#include "../native_port/src/eor_native_pc_texture_package.h"
#include "../native_port/src/eor_crc32.h"
#include <array>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>
#include <cstdio>
#include <cstdlib>
#undef assert
#define assert(check) do { if (!(check)) { \
 std::fprintf(stderr,"[HULK/TEST] %s:%d: %s\n",__FILE__,__LINE__,#check); \
 std::fflush(stderr);std::abort(); } } while(false)
using hulk::eor::BufferCrc32;
using namespace hulk::eor::textures;
namespace {
void U32(std::vector<std::byte>& b,uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(std::byte((v>>(8*i))&255u));}
void U64(std::vector<std::byte>& b,uint64_t v){U32(b,uint32_t(v));U32(b,uint32_t(v>>32));}
void Patch32(std::vector<std::byte>& b,size_t p,uint32_t v){for(unsigned i=0;i<4;++i)b[p+i]=std::byte((v>>(8*i))&255u);}
void Text(std::vector<std::byte>& b,std::string_view s){for(char c:s)b.push_back(std::byte(static_cast<uint8_t>(c)));}
std::vector<std::byte> Dds(){
 std::vector<std::byte> b(148,std::byte{0});
 Patch32(b,0,0x20534444);Patch32(b,4,124);Patch32(b,8,0x1007);
 Patch32(b,12,2);Patch32(b,16,2);Patch32(b,20,8);Patch32(b,28,1);
 Patch32(b,76,32);Patch32(b,80,4);Patch32(b,84,0x30315844);
 Patch32(b,108,0x1000);Patch32(b,128,87);Patch32(b,132,3);Patch32(b,140,1);
 for(uint32_t i=0;i<16;++i)b.push_back(std::byte(i));
 return b;
}
std::vector<std::byte> Package(const std::vector<std::byte>& payload){
 std::vector<std::byte> dir;U32(dir,0x12345678);U32(dir,BufferCrc32(payload));
 U64(dir,56);U64(dir,payload.size());
 std::vector<std::byte> out;Text(out,"HULKTPK1");
 U32(out,1);U32(out,32);U32(out,1);U32(out,24);U32(out,BufferCrc32(dir));U32(out,0);
 out.insert(out.end(),dir.begin(),dir.end());out.insert(out.end(),payload.begin(),payload.end());return out;
}
std::filesystem::path Save(const std::vector<std::byte>& bytes){
 auto path=std::filesystem::temp_directory_path()/
  ("hulk-pc-textures-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".hpk");
 std::ofstream f(path,std::ios::binary|std::ios::trunc);
 f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
 f.close();if(!f)throw std::runtime_error("Failed to write package test");return path;
}
template<class F>void Reject(F f){bool no=false;try{f();}catch(const std::exception&){no=true;}assert(no);}
}
int main(){
 const auto image=Dds();
 const auto r8=DecodeNativePcDds(0x87654321,
  []{std::vector<std::byte> b(149,std::byte{0});
    auto set=[&](size_t at,uint32_t v){for(unsigned i=0;i<4;++i)b[at+i]=std::byte((v>>(8*i))&255u);};
    set(0,0x20534444);set(4,124);set(8,0x100f);set(12,1);set(16,1);set(20,1);
    set(76,32);set(80,4);set(84,0x30315844);set(108,0x1000);
    set(28,1);set(128,28);set(132,3);set(140,1);b[148]=std::byte{0x7a};return b;}());
 assert(r8.dxgi_format==28 && r8.subresources[0].row_pitch_bytes==1 &&
        r8.subresources[0].size==1 && r8.bytes[148]==std::byte{0x7a});
 const auto parsed=DecodeNativePcDds(0x12345678,image);
 assert(parsed.hash==0x12345678 && parsed.dxgi_format==87 &&
        parsed.width==2 && parsed.height==2 && parsed.mip_levels==1 &&
        parsed.face_count==1 && parsed.subresources.size()==1 &&
        parsed.subresources[0].row_pitch_bytes==8 && parsed.subresources[0].size==16);
 auto path=Save(Package(image));
 struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove(p,e);}} cleanup{path};
 NativePcTexturePackage package(path);
 assert(package.IndexedTextureCount()==1 && !package.Load(0x12345679));
 auto loaded=package.Load(0x12345678);
 assert(loaded && loaded->bytes==image && loaded->subresources[0].offset==148);
 const auto broken_dds=std::vector<std::byte>(image.begin(),image.end()-1);
 Reject([&]{(void)DecodeNativePcDds(0x12345678,broken_dds);});
 auto corrupt=Package(image);
 corrupt[60+148+3]=std::byte{0xee};
 auto path2=Save(corrupt);
 struct Cleanup2{std::filesystem::path p;~Cleanup2(){std::error_code e;std::filesystem::remove(p,e);}} cleanup2{path2};
 NativePcTexturePackage damaged(path2);
 Reject([&]{(void)damaged.Load(0x12345678);});
 // A valid DDS with an incomplete cube marker is not accepted.
 auto invalid=image;Patch32(invalid,136,4);Patch32(invalid,112,0);
 Reject([&]{(void)DecodeNativePcDds(0x12345678,invalid);});
}
