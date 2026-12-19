// Developer-only private conversion into one checked host-native package.
// Original IND/ARC and Xenos tiling are consumed only by this offline tool.
#include "eor_native_dds_export.h"
#include "eor_original_texture_assets.h"
#include "eor_original_texture_mip_ranges.h"
#include "eor_native_pc_texture_package.h"
#include "eor_crc32.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace {
using namespace hulk::eor;
using namespace hulk::eor::textures;
namespace fs=std::filesystem;
std::string Hex(uint32_t value){
 std::ostringstream out;out<<std::hex<<std::uppercase<<std::setw(8)<<std::setfill('0')<<value;return out.str();
}
std::string Csv(std::string_view value){
 std::string out="\"";
 for(char ch:value){
  if(ch=='"')out+="\"\"";
  else if(ch=='\\r'||ch=='\\n')out+=' ';
  else out+=ch;
 }
 return out+'\"';
}
std::vector<std::byte> Convert(const OriginalTexture& image){
 if(!image.pinned_usa_index || !image.original_inline_section)
  throw std::invalid_argument("Missing authenticated original texture layout");
 if(image.verified_cube){
  const auto proof=DecodeOriginalStandaloneCube(image.original_bytes,image.hash,*image.original_inline_section);
  if(!proof || image.original_stream)throw std::invalid_argument("Unsupported source cube layout");
  std::array<PreparedHostImage,6> faces;
  for(size_t i=0;i<faces.size();++i)
   faces[i]=PrepareExplicitOriginalMips(proof->format,std::span(&proof->faces[i],1),image.original_bytes,{});
  auto bytes=EncodeNativeDds(faces);
  (void)DecodeNativePcDds(image.hash,bytes);
  return bytes;
 }
 if(!image.verified_gpu_mips || !image.original_mip_plan ||
    !image.original_mip_plan->absolute_source_offsets_proven)
  throw std::invalid_argument("No complete verified original mip chain");
 const auto& proof=*image.verified_gpu_mips;
 ValidateOriginalMipPayloadRanges(image.original_bytes,image.original_stream_bytes,
  *image.original_inline_section,*image.original_mip_plan,proof.format,proof.layouts);
 auto prepared=PrepareExplicitOriginalMips(proof.format,proof.layouts,image.original_bytes,image.original_stream_bytes);
 auto bytes=EncodeNativeDds(std::span(&prepared,1));
 (void)DecodeNativePcDds(image.hash,bytes);
 return bytes;
}
struct RemoveOnFailure {
 std::filesystem::path path;
 bool keep=false;
 ~RemoveOnFailure(){if(!keep){std::error_code e;std::filesystem::remove(path,e);}}
};
struct Entry {uint32_t hash=0,crc32=0;uint64_t offset=0,size=0;};
void Put32(std::vector<std::byte>& b,uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(std::byte((v>>(8*i))&255u));}
void Put64(std::vector<std::byte>& b,uint64_t v){Put32(b,uint32_t(v));Put32(b,uint32_t(v>>32));}
template<class Stream>void Write(Stream& f,std::span<const std::byte> b){
 f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
 if(!f)throw std::runtime_error("Cannot write native PC texture package");
}

template<class Char>int Run(int argc,Char** argv){
 if(argc!=5){
  std::cerr<<"Usage: hulk_export_native_textures USA_INDEX.IND TEXTURES.ARC TEXSTREAMS.ARC NEW_PRIVATE_OUTPUT_DIR\n";
  return 2;
 }
 const auto index=Index::LoadPinnedUsaGraphicsArchive(argv[1]);
 const auto assets=OriginalXboxTextureAssets::OpenPinnedUsa(argv[1],argv[2],argv[3]);
 auto hashes=std::vector<uint32_t>{};
 for(const auto& record:index.groups().at("Textures"))hashes.push_back(record.hash);
 std::sort(hashes.begin(),hashes.end());
 if(hashes.size()!=6669u || std::adjacent_find(hashes.begin(),hashes.end())!=hashes.end())
  throw std::invalid_argument("Pinned USA texture index census changed");
 const auto output=fs::weakly_canonical(fs::path(argv[4]));
 const fs::path source(HULK_EXPORT_SOURCE_ROOT);
 for(auto parent=output;;parent=parent.parent_path()){
  std::error_code ec;
  if(fs::equivalent(parent,source,ec)&&!ec)
   throw std::invalid_argument("Private PC texture output must be outside source checkout");
  if(parent==parent.parent_path())break;
 }
 if(!fs::create_directory(output))throw std::invalid_argument("Output must be a new directory");
 std::ofstream report(output/"texture_export.csv",std::ios::binary);
 if(!report)throw std::runtime_error("Cannot create texture conversion report");
 report<<"hash,status,bytes,detail\n";
 const auto temporary=output/"textures.hpk.tmp";
 RemoveOnFailure cleanup_file{temporary};
 const uint64_t data_start=kNativePcTexturePackageHeaderBytes+
  uint64_t(hashes.size())*kNativePcTexturePackageDirectoryEntryBytes;
 std::ofstream package(temporary,std::ios::binary|std::ios::trunc);
 if(!package)throw std::runtime_error("Cannot create native PC texture package");
 std::vector<std::byte> placeholder(static_cast<size_t>(data_start),std::byte{0});
 Write(package,placeholder);
 std::vector<Entry> entries;entries.reserve(hashes.size());
 size_t converted=0,failed=0;
 for(const auto hash:hashes){
  const auto key=Hex(hash);
  try{
   const auto original=assets.LoadHash(hash);
   if(!original)throw std::runtime_error("Original texture hash not present");
   auto bytes=Convert(*original);
   const auto pos=package.tellp();
   if(pos<0)throw std::runtime_error("Cannot query PC texture package offset");
   const uint64_t offset=static_cast<uint64_t>(pos);
   Write(package,bytes);
   entries.push_back({hash,BufferCrc32(bytes),offset,bytes.size()});
   ++converted;report<<key<<",converted,"<<bytes.size()<<",\n";
  }catch(const std::exception& error){
   ++failed;report<<key<<",failed,0,"<<Csv(error.what())<<"\n";
  }
  report.flush();
  if(!report)throw std::runtime_error("Cannot update texture conversion report");
 }
 package.close();
 if(!package)throw std::runtime_error("Cannot close native PC texture package payloads");
 report.close();
 if(!report)throw std::runtime_error("Cannot close texture conversion report");
 if(failed || entries.size()!=hashes.size()){
  std::cerr<<"Verified PC DDS textures converted: "<<converted<<"; failed: "<<failed
   <<". No incomplete textures.hpk retained; see texture_export.csv.\n";
  return 1;
 }
 std::vector<std::byte> directory;directory.reserve(entries.size()*kNativePcTexturePackageDirectoryEntryBytes);
 for(const auto& e:entries){Put32(directory,e.hash);Put32(directory,e.crc32);Put64(directory,e.offset);Put64(directory,e.size);}
 std::vector<std::byte> header;
 for(char c:std::string_view("HULKTPK1"))header.push_back(std::byte(static_cast<uint8_t>(c)));
 Put32(header,kNativePcTexturePackageVersion);Put32(header,kNativePcTexturePackageHeaderBytes);
 Put32(header,static_cast<uint32_t>(entries.size()));Put32(header,kNativePcTexturePackageDirectoryEntryBytes);
 Put32(header,BufferCrc32(directory));Put32(header,0);
 std::fstream patch(temporary,std::ios::binary|std::ios::in|std::ios::out);
 if(!patch)throw std::runtime_error("Cannot finalize native PC texture directory");
 patch.seekp(0);Write(patch,header);Write(patch,directory);patch.flush();patch.close();
 if(!patch)throw std::runtime_error("Failed to commit native PC texture package directory");
 fs::rename(temporary,output/"textures.hpk");
 cleanup_file.keep=true;
 std::cout<<"Complete native PC texture records converted: "<<converted
  <<"; package: "<<(output/"textures.hpk").string()<<'\n';
 return 0;
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){
#else
int main(int argc,char** argv){
#endif
 try{return Run(argc,argv);}
 catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 2;}
}
