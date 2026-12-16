#include "hulk_guest_image_format.h"
#include "kernel/crypto.h"
#include "xex/xex.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
std::string Sha1Hex(const std::vector<uint8_t>& bytes) {
  alignas(8) std::array<uint8_t,128> context{};
  std::array<uint8_t,20> digest{};
  crypto::ShaInit(context.data());
  crypto::ShaUpdate(context.data(),bytes.data(),bytes.size());
  crypto::ShaFinal(context.data(),digest.data());
  static constexpr char hex[]="0123456789abcdef";
  std::string result(40,'0');
  for(size_t i=0;i<digest.size();++i) {
    result[i*2]=hex[digest[i]>>4];
    result[i*2+1]=hex[digest[i]&15u];
  }
  return result;
}
bool ReadFile(const std::filesystem::path& path,std::vector<uint8_t>& bytes) {
  std::error_code ec;
  if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
  const auto size=std::filesystem::file_size(path,ec);
  if(ec||!size||size>(256u<<20))return false;
  std::ifstream in(path,std::ios::binary);
  if(!in)return false;
  bytes.resize(static_cast<size_t>(size));
  in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
  return in.good()||(in.eof()&&static_cast<size_t>(in.gcount())==bytes.size());
}
}
int main(int argc,char** argv) {
  if(argc!=4) {
    std::cerr<<"usage: hulk_xex_image_pack <USA-XEX> <output-bin> <expected-sha1>\n";
    return 2;
  }
  try {
    const std::filesystem::path source=argv[1],destination=argv[2];
    const std::string expected=argv[3];
    std::vector<uint8_t> file;
    if(!ReadFile(source,file)) {
      std::cerr<<"source USA XEX is missing, unreadable or exceeds the private build bound\n";
      return 1;
    }
    const auto actual=Sha1Hex(file);
    if(actual!=expected) {
      std::cerr<<"source USA XEX SHA-1 does not match the build-time authenticated fingerprint\n";
      return 1;
    }
    xex::Image image;std::string error;
    if(!image.Load(file,error)) {
      std::cerr<<"pinned XEX loader rejected authenticated USA image: "<<error<<"\n";
      return 1;
    }
    std::vector<uint8_t> encoded;
    if(!hulk::xexrecomp::EncodeBuiltinGuestImage(image,actual,encoded,error)) {
      std::cerr<<"USA image serialization rejected: "<<error<<"\n";
      return 1;
    }
    std::error_code ec;
    std::filesystem::create_directories(destination.parent_path(),ec);
    if(ec) {
      std::cerr<<"cannot create embedded image output directory: "<<ec.message()<<"\n";
      return 1;
    }
    auto temporary=destination;temporary+=L".tmp";
    {
      std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
      if(!out) {
        std::cerr<<"cannot create embedded image output\n";return 1;
      }
      out.write(reinterpret_cast<const char*>(encoded.data()),
                static_cast<std::streamsize>(encoded.size()));
      out.flush();
      if(!out.good()) {
        out.close();std::filesystem::remove(temporary,ec);
        std::cerr<<"cannot write complete embedded image output\n";return 1;
      }
    }
    std::filesystem::remove(destination,ec);ec.clear();
    std::filesystem::rename(temporary,destination,ec);
    if(ec) {
      std::filesystem::remove(temporary);
      std::cerr<<"cannot atomically install embedded image output: "<<ec.message()<<"\n";
      return 1;
    }
    std::cout<<"embedded authenticated USA image: "<<image.memory.size()
             <<" guest bytes, "<<encoded.size()<<" resource bytes, SHA-1 "<<actual<<"\n";
    return 0;
  } catch(const std::exception& error) {
    std::cerr<<"embedded USA image packer failed: "<<error.what()<<"\n";
    return 1;
  } catch(...) {
    std::cerr<<"embedded USA image packer failed with an unknown exception\n";
    return 1;
  }
}
