#pragma once
#include <cstdint>
#include <bit>
#include <cmath>

namespace hulk::eor::source_fields {
// Source identities from authenticated USA registration records and their
// absolute CTR thunks. Only listed addresses are handled. The caller must
// provide live, valid source-layout frames/objects and exclusive access.
// This is native C++, not a PPC interpreter or a general fallback.
// Floating operations require IEEE binary32 round-to-nearest-even, no
// fast-math or implicit contraction, and finite inputs/intermediates.
// Nonfinite/exceptional PPC floating point behavior is not claimed.
template<class Ops> bool TryBuildOriginalContextLeaf(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  const auto get_byte=[&](U offset,U shift,U mask){const auto owner=ops.ReadWord(frame+12u);const auto attr=ops.ReadWord(frame+4u);ops.WriteByte(attr+12u,(ops.ReadByte(owner+offset)>>shift)&mask);};
  const auto get_zero=[&](U offset){const auto owner=ops.ReadWord(frame+12u);const auto attr=ops.ReadWord(frame+4u);ops.WriteByte(attr+12u,ops.ReadWord(owner+offset)==0u);};
  const auto set_arg=[&](U owner_slot,U offset,bool word){const auto args=ops.ReadWord(frame);const auto owner=ops.ReadWord(frame+owner_slot);const auto value=ops.ReadWord(args);if(word)ops.WriteWord(owner+offset,ops.ReadWord(value+12u));else ops.WriteByte(owner+offset,ops.ReadByte(value+12u));};
  switch(method){
    case 0x823d3dd8u: case 0x8213d080u:
    case 0x823e8fa8u: case 0x8217ddb0u:
    case 0x82401428u: case 0x8215da80u:
    case 0x824152a0u: case 0x82174510u:
    case 0x8242b458u: case 0x821657b0u:
    case 0x8244b198u: case 0x82163610u:
    case 0x82459ac8u: case 0x8215ff10u:
    case 0x8245eca0u: case 0x8214b370u:
    case 0x8246f840u: case 0x82118440u:
    case 0x82485568u: case 0x82149c50u:
    case 0x8248e8f8u: case 0x82183910u:
    case 0x8249ac78u: case 0x8211b6f0u:
      get_byte(976u,5u,1u);return true;
    case 0x82401458u: case 0x82128d40u:
    case 0x82430c08u: case 0x8218f1a0u:
    case 0x8245ece8u: case 0x821484f0u:
      get_byte(1210u,7u,1u);return true;
    case 0x8221d6f8u: case 0x8216c280u:
    case 0x8221da78u: case 0x8214cbc0u:
      get_byte(969u,0u,255u);return true;
    case 0x824637f8u: case 0x82119880u:
      get_byte(1380u,0u,255u);return true;
    case 0x8248e928u: case 0x8213c700u:
    case 0x8249acb0u: case 0x8212bfc0u:
      get_byte(1388u,0u,255u);return true;
    case 0x823d3df0u: case 0x8212e220u:
      get_byte(1400u,0u,255u);return true;
    case 0x8244b088u: case 0x82178180u:
      get_byte(1464u,0u,255u);return true;
    case 0x82459c50u: case 0x82182290u:
      get_byte(1468u,0u,255u);return true;
    case 0x823e8fd8u: case 0x82114530u:
      get_byte(1497u,0u,255u);return true;
    case 0x823e8fc0u: case 0x8215adc0u:
      get_byte(1498u,0u,255u);return true;
    case 0x823e8ff0u: case 0x82160180u:
      get_byte(1499u,0u,255u);return true;
    case 0x82459df8u: case 0x8211cf90u:
      get_byte(1500u,0u,255u);return true;
    case 0x8246f828u: case 0x8215bc80u:
      get_byte(1509u,0u,255u);return true;
    case 0x82430b18u: case 0x82117740u:
      get_byte(1510u,0u,255u);return true;
    case 0x823d3c40u: case 0x8214c6d0u:
    case 0x8242b4f8u: case 0x82133cf0u:
      get_byte(1516u,0u,255u);return true;
    case 0x8242b510u: case 0x82179690u:
      get_byte(1517u,0u,255u);return true;
    case 0x8242b3c8u: case 0x8213ed40u:
      get_byte(1581u,0u,255u);return true;
    case 0x824153a0u: case 0x8213b020u:
      {
      const auto owner=ops.ReadWord(frame+12u);const auto attr=ops.ReadWord(frame+4u);
      const auto f=[&](U offset){return std::bit_cast<float>(ops.ReadWord(owner+offset));};
      const float sy=f(1424u),y=f(84u),dy=y-sy;
      const float sz=f(1428u),z=f(88u),dz=z-sz;
      const float sx=f(1420u),x=f(80u),dx=x-sx;
      const float square=dy*dy;
      const float sum=std::fma(dz,dz,square);
      ops.WriteWord(attr+12u,std::bit_cast<U>(std::fma(dx,dx,sum)));return true;
    }
    case 0x82459da0u: case 0x821585c0u:
      return true; // Original body is a single BLR, not an unimplemented method.
    case 0x8245ecb8u: case 0x82136ff0u:
      set_arg(12u,1470u,false);return true;
    case 0x8242b470u: case 0x82149fb0u:
      set_arg(12u,1580u,false);return true;
    case 0x8244b728u: case 0x82120e20u:
      set_arg(12u,1608u,false);return true;
    case 0x82485580u: case 0x82188cc0u:
    case 0x8248e910u: case 0x82121520u:
    case 0x8249ac90u: case 0x82144400u:
      set_arg(12u,1420u,true);return true;
    case 0x8242b488u: case 0x821516f0u:
      set_arg(12u,1584u,true);return true;
    case 0x8242b448u: case 0x8216b700u:
      ops.WriteByte(ops.ReadWord(frame+12u)+1582u,1u);return true;
    case 0x82430e08u: case 0x82122bf0u:
      set_arg(8u,70u,false);return true;
    case 0x823dbf88u: case 0x82141af0u:
    case 0x823dcc70u: case 0x821387f0u:
    case 0x8240b448u: case 0x82134a50u:
    case 0x82430ac0u: case 0x821641c0u:
    case 0x82452750u: case 0x82117430u:
    case 0x8247b8f8u: case 0x82117a20u:
    case 0x8247f538u: case 0x8216fea0u:
    case 0x82485450u: case 0x82130950u:
    case 0x8248e7e0u: case 0x821412b0u:
    case 0x8249ab60u: case 0x82183880u:
      get_zero(1216u);return true;
    case 0x8242b4a0u: case 0x8218cee0u:
      get_zero(1440u);return true;
    case 0x8221e1e0u: case 0x8217d330u:
      get_zero(1656u);return true;
    case 0x823f9340u: case 0x82187130u:
    case 0x82441b58u: case 0x821678e0u:
      {
      const auto attr=ops.ReadWord(frame+4u);const auto owner=ops.ReadWord(frame+12u);
      ops.WriteByte(attr+12u,0u);const auto value=ops.ReadWord(owner+1216u);const auto result=ops.ReadWord(frame+4u);
      ops.WriteByte(result+12u,value==0u);return true;
    }
    default:return false;
  }
}
} // namespace hulk::eor::source_fields
