#include "../native_port/src/eor_native_dds_export.h"
#include <cstdlib>
#include <iostream>
using namespace hulk::eor::textures;
namespace {
void Check(bool value) {if(!value)std::abort();}
uint32_t Word(const std::vector<std::byte>& bytes,size_t pos) {
  uint32_t value=0;
  for(unsigned i=0;i<4;++i)value|=std::to_integer<uint32_t>(bytes.at(pos+i))<<(8*i);
  return value;
}
template<class F>void Reject(F f) {
  bool rejected=false;try {f();} catch(const std::invalid_argument&) {rejected=true;}
  Check(rejected);
}
LinearHostMip Level(uint32_t w,uint32_t h,uint32_t pitch,size_t bytes,unsigned char fill) {
  return {w,h,pitch,std::vector<std::byte>(bytes,std::byte{fill})};
}
}
int main() {
  PreparedHostImage image{XenosTextureFormat::BC1,{
      Level(7,5,16,32,1),Level(3,2,8,8,2),Level(1,1,8,8,3)}};
  const auto d=EncodeNativeDds(std::span(&image,1));
  Check(d.size()==196 && Word(d,0)==0x20534444 && Word(d,4)==124);
  Check(Word(d,12)==5 && Word(d,16)==7 && Word(d,20)==32 && Word(d,28)==3);
  Check(Word(d,84)==0x30315844 && Word(d,128)==71 && Word(d,132)==3);
  Check(Word(d,8)==0xa1007 && Word(d,108)==0x401008);
  Check(d[148]==std::byte{1} && d[180]==std::byte{2} && d[188]==std::byte{3});
  struct Format {XenosTextureFormat source;uint32_t dxgi,block_bytes;};
  for(const auto f:std::array<Format,5>{{
      {XenosTextureFormat::BC2,74,16},{XenosTextureFormat::BC3,77,16},
      {XenosTextureFormat::BC4,80,8},{XenosTextureFormat::BC5,83,16},
      {XenosTextureFormat::RGBA16F,10,8}}}) {
    PreparedHostImage m{f.source,{Level(1,1,f.block_bytes,f.block_bytes,42)}};
    const auto data=EncodeNativeDds(std::span(&m,1));
    Check(Word(data,128)==f.dxgi && data.size()==148+f.block_bytes);
    Check(data.back()==std::byte{42});
  }
  PreparedHostImage bgra{XenosTextureFormat::RGBA8,{Level(2,1,8,8,17)}};
  Check(Word(EncodeNativeDds(std::span(&bgra,1)),128)==87);
  PreparedHostImage gray{XenosTextureFormat::R8,{Level(2,1,2,2,0)}};
  gray.mips[0].blocks={std::byte{31},std::byte{222}};
  const auto rgba=EncodeNativeDds(std::span(&gray,1));
  Check(Word(rgba,128)==28 && Word(rgba,20)==8 && rgba.size()==156);
  for(size_t i=148;i<152;++i)Check(rgba[i]==std::byte{31});
  for(size_t i=152;i<156;++i)Check(rgba[i]==std::byte{222});
  std::array<PreparedHostImage,6> cube;
  for(unsigned i=0;i<cube.size();++i)
    cube[i]={XenosTextureFormat::BC3,{Level(4,4,16,16,static_cast<unsigned char>(i))}};
  const auto c=EncodeNativeDds(cube);
  Check(c.size()==244 && Word(c,112)==0xfe00 && Word(c,136)==4 && Word(c,140)==1);
  for(size_t i=0;i<6;++i)Check(c[148+16*i]==std::byte(i));
  Reject([&]{EncodeNativeDds(std::span(cube).first(5));});
  cube[5].format=XenosTextureFormat::BC2;Reject([&]{EncodeNativeDds(cube);});
  image.mips[1].row_pitch_bytes=7;Reject([&]{EncodeNativeDds(std::span(&image,1));});
  image.mips[1].row_pitch_bytes=8;image.mips.push_back(Level(1,1,8,8,0));
  Reject([&]{EncodeNativeDds(std::span(&image,1));});
  Reject([]{EncodeNativeDds({});});
  std::cout<<"Native DDS layout, format, mip, cube and invalid source tests: PASS\n";
}
