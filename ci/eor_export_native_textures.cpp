// Developer-only private resource conversion, using the SAME verified
// USA decoder as the game renderer. No SDK, game launch or GPU required.
#include "eor_native_dds_export.h"
#include "eor_original_texture_assets.h"
#include "eor_original_texture_mip_ranges.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace hulk::eor;
using namespace hulk::eor::textures;
std::string Hex(uint32_t value) {
  std::ostringstream out;out<<std::hex<<std::uppercase<<std::setw(8)<<std::setfill('0')<<value;
  return out.str();
}
std::vector<std::byte> Convert(const OriginalTexture& image) {
  if(!image.pinned_usa_index || !image.original_inline_section)
    throw std::invalid_argument("Missing authenticated original texture layout");
  if(image.verified_cube) {
    const auto proof=DecodeOriginalStandaloneCube(image.original_bytes,image.hash,
        *image.original_inline_section);
    if(!proof || image.original_stream)
      throw std::invalid_argument("Unsupported source cube layout");
    std::array<PreparedHostImage,6> faces;
    for(size_t i=0;i<faces.size();++i)
      faces[i]=PrepareExplicitOriginalMips(proof->format,
          std::span(&proof->faces[i],1),image.original_bytes,{});
    return EncodeNativeDds(faces);
  }
  if(!image.verified_gpu_mips || !image.original_mip_plan ||
     !image.original_mip_plan->absolute_source_offsets_proven)
    throw std::invalid_argument("No complete verified original mip chain");
  const auto& proof=*image.verified_gpu_mips;
  ValidateOriginalMipPayloadRanges(image.original_bytes,image.original_stream_bytes,
      *image.original_inline_section,*image.original_mip_plan,proof.format,proof.layouts);
  auto prepared=PrepareExplicitOriginalMips(proof.format,proof.layouts,
      image.original_bytes,image.original_stream_bytes);
  return EncodeNativeDds(std::span(&prepared,1));
}
void Write(const std::filesystem::path& path,std::span<const std::byte> bytes) {
  auto temp=path;temp+=".tmp";
  try {
    std::ofstream file(temp,std::ios::binary|std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    file.close();
    if(!file)throw std::runtime_error("Cannot write complete DDS");
    std::filesystem::rename(temp,path);
  } catch(...) {
    std::error_code ignored;std::filesystem::remove(temp,ignored);throw;
  }
}
std::string Csv(std::string_view value) {
  std::string out="\"";
  for(const char ch:value) {
    if(ch=='"')out+="\"\"";
    else if(ch=='\r'||ch=='\n')out+=' ';
    else out+=ch;
  }
  return out+'"';
}
template<class Char>int Run(int argc,Char** argv) {
  if(argc!=5) {
    std::cerr<<"Usage: hulk_export_native_textures INDEX.IND TEXTURES.ARC TEXSTREAMS.ARC NEW_PRIVATE_OUTPUT_DIR\n";
    return 2;
  }
  const auto index=Index::LoadPinnedUsaGraphicsArchive(argv[1]);
  const auto assets=OriginalXboxTextureAssets::OpenPinnedUsa(argv[1],argv[2],argv[3]);
  const auto output=std::filesystem::weakly_canonical(std::filesystem::path(argv[4]));
  const std::filesystem::path source(HULK_EXPORT_SOURCE_ROOT);
  // Require a fresh output directory outside the repository, including
  // aliases/symlinks to the repository checked with filesystem identity.
  for(auto parent=output;;parent=parent.parent_path()) {
    std::error_code ec;
    if(std::filesystem::equivalent(parent,source,ec)&&!ec)
      throw std::invalid_argument("Private DDS output must be outside source checkout");
    if(parent==parent.parent_path())break;
  }
  if(!std::filesystem::create_directory(output))
    throw std::invalid_argument("Output must be a new directory");
  std::ofstream report(output/"texture_export.csv",std::ios::binary);
  if(!report)throw std::runtime_error("Cannot create texture report");
  report<<"hash,status,bytes,detail\n";
  size_t ok=0,failed=0;
  for(const auto& record:index.groups().at("Textures")) {
    const auto key=Hex(record.hash);
    try {
      const auto original=assets.LoadHash(record.hash);
      if(!original)throw std::runtime_error("Original hash no longer present");
      const auto bytes=Convert(*original);
      Write(output/(key+".dds"),bytes);
      ++ok;report<<key<<",converted,"<<bytes.size()<<",\n";
    } catch(const std::exception& error) {
      ++failed;report<<key<<",failed,0,"<<Csv(error.what())<<"\n";
    }
    report.flush();
    if(!report)throw std::runtime_error("Cannot write texture conversion report");
  }
  std::cout<<"Verified DDS conversions: "<<ok<<"; failed: "<<failed<<'\n';
  return failed?1:0;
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
