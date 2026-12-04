// Offline shader specialization only. Uses the existing original-EoR
// post-filter PWL lowering without copying the implementation into the PC mod.
#include "eor_spirv_cube_gamma.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>
int main(int argc,char** argv){
 try {
  if(argc!=4)throw std::invalid_argument("usage: sm3_gamma_lower source.spv mask output.spv");
  const std::filesystem::path in(argv[1]),out(argv[3]);
  size_t end=0;const auto mask=std::stoul(argv[2],&end,0);
  if(end!=std::string(argv[2]).size()||mask>0xffffu||
     std::filesystem::exists(out)||!std::filesystem::is_regular_file(in))
   throw std::invalid_argument("mask or paths");
  const auto n=std::filesystem::file_size(in);
  if(n<20||n>8u*1024u*1024u||n%4)throw std::invalid_argument("SPIR-V extent");
  std::ifstream f(in,std::ios::binary);std::vector<unsigned char> data(static_cast<size_t>(n));
  if(!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size())))
   throw std::runtime_error("input read");
  std::vector<uint32_t> words(data.size()/4);
  for(size_t i=0;i<words.size();++i)
   words[i]=uint32_t(data[4*i])|(uint32_t(data[4*i+1])<<8)|(uint32_t(data[4*i+2])<<16)|(uint32_t(data[4*i+3])<<24);
  if(words[0]!=0x07230203u||words[4]!=0||!words[3]||words[3]>1000000u)
   throw std::invalid_argument("SPIR-V header");
  for(size_t i=5;i<words.size();){
   const auto count=words[i]>>16;
   if(!count||count>words.size()-i)throw std::invalid_argument("SPIR-V instruction extent");
   i+=count;
  }
  auto result=hulk::eor::aot::LowerOriginalCubeGamma(words,static_cast<uint16_t>(mask));
  if(result.size()>8u*1024u*1024u/4)throw std::invalid_argument("output extent");
  data.resize(result.size()*4);
  for(size_t i=0;i<result.size();++i)
   for(unsigned b=0;b<4;++b)data[4*i+b]=static_cast<unsigned char>(result[i]>>(8*b));
  std::ofstream g(out,std::ios::binary|std::ios::trunc);
  if(!g.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()))||
     !(g.flush()))throw std::runtime_error("output write");
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
