#include "eor_native_attributes.h"
#include "eor_runtime_vertex_float.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>

namespace hulk::eor::model {
namespace {
uint32_t ComponentBytes(AttributeEncoding e) {
  switch(e) {
    case AttributeEncoding::BigFloat32:return 4;
    case AttributeEncoding::BigFloat16:
    case AttributeEncoding::BigUNorm16:
    case AttributeEncoding::BigSNorm16:
    case AttributeEncoding::BigSInt16:
    case AttributeEncoding::BigUInt16:return 2;
    case AttributeEncoding::BigUInt10_10_10:
    case AttributeEncoding::BigSNorm10_10_10:return 4;
    case AttributeEncoding::BigArgb8:
    case AttributeEncoding::UNorm8:
    case AttributeEncoding::SNorm8:
    case AttributeEncoding::UInt8:
    case AttributeEncoding::XdkBlendIndicesUInt8x4:return 1;
  }
  throw std::invalid_argument("Unknown verified EoR vertex attribute encoding");
}
uint32_t Read16(const std::byte* p) noexcept {
  return (uint32_t(std::to_integer<uint8_t>(p[0]))<<8) |
          uint32_t(std::to_integer<uint8_t>(p[1]));
}
uint32_t Read32(const std::byte* p) noexcept {
  return (Read16(p)<<16)|Read16(p+2);
}
float HalfToFloat(uint32_t raw) noexcept {
  return std::bit_cast<float>(OriginalVertexHalfBits(static_cast<uint16_t>(raw)));
}
float Convert(const std::byte* p, AttributeEncoding e) {
  switch(e) {
    case AttributeEncoding::BigFloat32:return std::bit_cast<float>(Read32(p));
    case AttributeEncoding::BigFloat16:return HalfToFloat(Read16(p));
    case AttributeEncoding::BigUNorm16:return float(Read16(p))/65535.f;
    case AttributeEncoding::BigSNorm16: {
      const int32_t raw=int32_t(Read16(p));
      const int32_t signedValue=(raw&0x8000)?raw-0x10000:raw;
      return std::max(-1.f,float(signedValue)/32767.f);
    }
    case AttributeEncoding::BigArgb8:
    case AttributeEncoding::UNorm8:return float(std::to_integer<uint8_t>(*p))/255.f;
    case AttributeEncoding::SNorm8: {
      const int32_t raw=int32_t(std::to_integer<uint8_t>(*p));
      const int32_t signedValue=(raw&0x80)?raw-0x100:raw;
      return std::max(-1.f,float(signedValue)/127.f);
    }
    case AttributeEncoding::UInt8:
    case AttributeEncoding::XdkBlendIndicesUInt8x4:return float(std::to_integer<uint8_t>(*p));
    case AttributeEncoding::BigUInt16:return float(Read16(p));
    case AttributeEncoding::BigSInt16: {
      const auto v=Read16(p);return float((v&0x8000u)?int32_t(v)-65536:int32_t(v));
    }
    case AttributeEncoding::BigUInt10_10_10:
    case AttributeEncoding::BigSNorm10_10_10:break; // packed as a whole DWORD below
  }
  throw std::invalid_argument("Unknown verified EoR vertex attribute encoding");
}
}
std::vector<VerifiedAttributeLayout> DecodeOriginalXboxAttributeLayouts(
    const NativeIndexedMesh& mesh) {
  if(mesh.original_attribute_count<2 ||
     mesh.original_attribute_count!=mesh.original_attribute_declarations.size() ||
     mesh.original_vertex_stride<12 || mesh.original_vertex_stride>192 ||
     mesh.original_vertex_stride%4)
    throw std::invalid_argument("Original Xbox mesh attribute table incomplete");
  const auto& declarations=mesh.original_attribute_declarations;
  const auto first=declarations.front();
  const auto byte=[](std::byte item) noexcept {
    return std::to_integer<uint8_t>(item);
  };
  // Original EoR source header's first entry is a 12-byte float XYZ,
  // followed by packed attributes and the final compact declaration.
  if(byte(first[0])!=2 || byte(first[1])!=0 ||
     byte(first[2])!=0 || byte(first[3])!=12)
    throw std::invalid_argument("Original Xbox mesh position layout changed");
  std::vector<VerifiedAttributeLayout> result;
  result.reserve(declarations.size()-2u);
  uint32_t offset=12;
  std::array<uint8_t,256> used_texcoords{};
  bool normal=false,tangent=false,color=false,weights=false,indices=false;
  for(size_t i=1;i<declarations.size();++i) {
    const auto& entry=declarations[i];
    const uint8_t type=byte(entry[0]),usage=byte(entry[1]),
                  usage_index=byte(entry[2]),end=byte(entry[3]);
    if(i+1u==declarations.size()) {
      if(type!=0 || usage!=5 || end!=0)
        throw std::invalid_argument("Original Xbox vertex terminator changed");
      // In the USA archive a zero end can describe one final BE FLOAT1.
      // Distinguish its modulo-16384 vertex ordinal from unrelated padding.
      if(!used_texcoords[usage_index] && offset+4u==mesh.original_vertex_stride &&
         !mesh.positions.empty() && mesh.positions.size()<=UINT16_MAX &&
         mesh.original_vertex_stream.size()==mesh.positions.size()*mesh.original_vertex_stride) {
        bool ordinal=true;
        for(size_t v=0;v<mesh.positions.size();++v) {
          const auto* lane=mesh.original_vertex_stream.data()+v*mesh.original_vertex_stride+offset;
          if(Read32(lane)!=std::bit_cast<uint32_t>(static_cast<float>(v%16384u))) {
            ordinal=false;
            break;
          }
        }
        if(ordinal)result.push_back({offset,1u,AttributeEncoding::BigFloat32});
      }
      break;
    }
    VerifiedAttributeLayout layout{};
    layout.original_byte_offset=offset;
    if(type==0x10u && usage==3u && usage_index==0u && !normal) {
      normal=true;layout.components=4;layout.encoding=AttributeEncoding::SNorm8;
    } else if(type==0x10u && usage==6u && usage_index==0u && !tangent) {
      tangent=true;layout.components=4;layout.encoding=AttributeEncoding::SNorm8;
    } else if(type==0x2eu && usage==5u && !used_texcoords[usage_index]) {
      used_texcoords[usage_index]=1;
      layout.components=4;layout.encoding=AttributeEncoding::BigFloat16;
    } else if(type==0x10u && usage==10u && usage_index==0u && !color) {
      color=true;layout.components=4;layout.encoding=AttributeEncoding::BigArgb8;
    } else if(type==0x10u && usage==1u && usage_index==0u && !weights) {
      weights=true;layout.components=4;layout.encoding=AttributeEncoding::UNorm8;
    } else if(type==0x11u && usage==2u && usage_index==0u && !indices) {
      indices=true;layout.components=4;layout.encoding=AttributeEncoding::UInt8;
    } else {
      throw std::invalid_argument("Unsupported or ambiguous original Xbox attribute");
    }
    const uint32_t encoded_bytes=layout.encoding==AttributeEncoding::BigFloat16 ? 8u:4u;
    if(uint32_t(end)!=offset+encoded_bytes || end>mesh.original_vertex_stride)
      throw std::invalid_argument("Original Xbox declaration byte ends mismatch mesh stride");
    offset=end;
    result.push_back(layout);
  }
  return result;
}
std::vector<HostAttribute> DecodeVerifiedAttribute(
    const NativeIndexedMesh& mesh, VerifiedAttributeLayout layout) {
  return DecodeVerifiedAttributeBytes(mesh.original_vertex_stream,
      mesh.original_vertex_stride,mesh.positions.size(),layout);
}
namespace {
std::vector<HostAttribute> DecodeAttributeBytes(
    std::span<const std::byte> source,uint32_t stride,size_t vertex_count,
    VerifiedAttributeLayout layout,bool runtime_float) {
  const uint32_t bytes=ComponentBytes(layout.encoding);
  const bool packed=layout.encoding==AttributeEncoding::BigUInt10_10_10 ||
                    layout.encoding==AttributeEncoding::BigSNorm10_10_10;
  if(stride<4 || stride>192 || stride%4 ||
     !layout.components || layout.components>4 ||
     ((layout.encoding==AttributeEncoding::BigArgb8 ||
       layout.encoding==AttributeEncoding::XdkBlendIndicesUInt8x4) && layout.components!=4) ||
     layout.original_byte_offset>stride ||
     (packed ? (layout.components!=3 || bytes>stride-layout.original_byte_offset) :
      uint32_t(layout.components)*bytes>stride-layout.original_byte_offset) ||
     vertex_count>SIZE_MAX/stride ||
     source.size()!=vertex_count*stride)
    throw std::invalid_argument("Unverified/out-of-range EoR vertex attribute layout");
  std::vector<HostAttribute> out;
  out.reserve(vertex_count);
  for(size_t i=0;i<vertex_count;++i) {
    HostAttribute value{};
    const std::byte* p=source.data()+i*stride+layout.original_byte_offset;
    if(packed) {
      const uint32_t word=Read32(p);
      for(uint32_t c=0;c<3;++c) {
        const uint32_t raw=(word>>(c*10u))&1023u;
        if(layout.encoding==AttributeEncoding::BigUInt10_10_10)value[c]=float(raw);
        else {
          const int32_t sn=(raw&512u)?int32_t(raw)-1024:int32_t(raw);
          value[c]=std::max(-1.f,float(sn)/511.f);
        }
      }
      out.push_back(value);
      continue;
    }
    for(uint32_t c=0;c<layout.components;++c) {
      // A big-endian D3DCOLOR word is A,R,G,B in memory. The XDK
      // declaration fetch presents R,G,B,A to the shader.
      // Build 361, private 12.rdc: the captured uint4 index lanes are
      // reversed relative to their paired UNORM8 weights. All seven
      // independent live skin streams agree (6027 vertices; six nontrivial).
      // Fix the exact XDK skin semantic, not arbitrary UBYTE4 data.
      const uint32_t component=layout.encoding==AttributeEncoding::BigArgb8 ? (c+1u)%4u :
          layout.encoding==AttributeEncoding::XdkBlendIndicesUInt8x4 ? 3u-c : c;
      const float v=Convert(p+component*bytes,layout.encoding);
      // IEEE Float32/16 are actual shader inputs in the live Draw ABI.
      // Only this path may retain a special value. Never synthesize
      // a zero, clamp a source float, or admit a non-float encoding.
      if(!OriginalVertexFloatFinite(std::bit_cast<uint32_t>(v)) &&
         !(runtime_float && (layout.encoding==AttributeEncoding::BigFloat32 ||
                            layout.encoding==AttributeEncoding::BigFloat16)))
        throw std::invalid_argument("Nonfinite original EoR vertex attribute");
      value[c]=v;
    }
    out.push_back(value);
  }
  return out;
}
} // namespace
std::vector<HostAttribute> DecodeVerifiedAttributeBytes(
    std::span<const std::byte> source,uint32_t stride,size_t vertex_count,
    VerifiedAttributeLayout layout) {
  return DecodeAttributeBytes(source,stride,vertex_count,layout,false);
}
std::vector<HostAttribute> DecodeRuntimeAttributeBytes(
    std::span<const std::byte> source,uint32_t stride,size_t vertex_count,
    VerifiedAttributeLayout layout) {
  return DecodeAttributeBytes(source,stride,vertex_count,layout,true);
}
}
