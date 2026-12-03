#pragma once
#include "Sm3MaterialRuns.h"
#include <limits>

namespace hulkpc::sm3 {
// Witnessed by original x86 PC consumer 0x5a3d83 and 0x5a3ee0.
// The slot holds a resource wrapper, fallback texture descriptor, and
// sampler override word. The descriptor's +0x18 is the D3D9 base texture.
inline constexpr std::array<uint8_t,48> OriginalTextureSlotPS{{
 0x0f,0xb7,0x0e,0x03,0x4d,0x14,0x8b,0x55,0x10,0xc1,0xe1,0x04,0x03,0xca,0x8b,0x79,
 0x04,0x8b,0x11,0x23,0xc3,0x03,0x45,0x14,0x85,0xd2,0x89,0x7d,0xf0,0x8b,0x79,0x08,
 0x8b,0x4d,0x08,0x74,0x08,0xff,0xb2,0xf4,0x01,0x00,0x00,0xeb,0x03,0xff,0x75,0xf0}};
inline constexpr std::array<uint8_t,31> OriginalTextureSlotVS{{
 0xc1,0xe1,0x04,0x03,0xca,0x8b,0x11,0x8b,0x49,0x04,0x25,0xff,0x01,0x00,0x00,0x03,
 0x45,0x08,0x85,0xd2,0x74,0x08,0xff,0xb2,0xf4,0x01,0x00,0x00,0xeb,0x01,0x51}};
inline constexpr std::array<uint8_t,15> OriginalTextureBindPS{{
 0x56,0x57,0x8b,0x7c,0x24,0x10,0x85,0xff,0x8b,0xf1,0x74,0x05,0x8b,0x4f,0x18}};
inline constexpr std::array<uint8_t,23> OriginalTextureBindVS{{
 0x8b,0x54,0x24,0x04,0x8b,0x44,0x24,0x08,0x81,0xc2,0x01,0x01,0x00,0x00,0x85,0xc0,
 0x56,0x74,0x05,0x8b,0x70,0x18,0xeb}};
struct OriginalTextureWitness {
 uint32_t descriptor{},native{},samplerOverride{};
 bool resourcePath{};
};
// No COM call or dereference of a native texture pointer. The caller must
// compare the result against a real GetTexture reference before using it.
// The input is a separately authenticated PC texture slot, NOT Xbox bytes.
template<class Reader>
bool ReadOriginalTexture(Reader&& read,unsigned stage,const RawMaterialSlot& slot,OriginalTextureWitness& out){
 if(stage!=1&&stage!=2)return false;
 auto check=[&](uint32_t addr,const auto& expected){
  auto b=expected;return read(addr,b.data(),b.size())&&b==expected;
 };
 if(stage==1){
  if(!check(0x5a3ee0,OriginalTextureSlotVS)||!check(0x5dece1,OriginalTextureBindVS))return false;
 }else if(!check(0x5a3d83,OriginalTextureSlotPS)||!check(0x5debe6,OriginalTextureBindPS))return false;
 auto word=[&](uint32_t base,uint32_t offset,uint32_t& outWord){
  if(base<0x10000||offset>(std::numeric_limits<uint32_t>::max)()-base||
     base+offset>(std::numeric_limits<uint32_t>::max)()-3)return false;
  std::array<uint8_t,4> b{};
  if(!read(base+offset,b.data(),4))return false;
  outWord=uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);
  return true;
 };
 OriginalTextureWitness w;w.resourcePath=slot[0]!=0;w.samplerOverride=slot[2];
 if(w.resourcePath){if(!word(slot[0],0x1f4,w.descriptor))return false;}
 else w.descriptor=slot[1];
 if(!w.descriptor||!word(w.descriptor,0x18,w.native)||w.native<0x10000)return false;
 // A resource-backed descriptor must still be the same after the read.
 uint32_t second=0;
 if(w.resourcePath&&(!word(slot[0],0x1f4,second)||second!=w.descriptor))return false;
 if(!word(w.descriptor,0x18,second)||second!=w.native)return false;
 out=w;return true;
}
}
