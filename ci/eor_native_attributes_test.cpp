#include "../native_port/src/eor_native_attributes.h"
#include "../native_port/src/eor_runtime_vertex_float.h"
#include <cassert>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <iterator>
#include <stdexcept>
#include <vector>
using namespace hulk::eor::model;
namespace {
void U16(std::vector<std::byte>& b,uint16_t x) {b.push_back(std::byte(x>>8));b.push_back(std::byte(x));}
void U32(std::vector<std::byte>& b,uint32_t x) {U16(b,uint16_t(x>>16));U16(b,uint16_t(x));}
void F32(std::vector<std::byte>& b,float x) {U32(b,std::bit_cast<uint32_t>(x));}
template<class F> void Reject(F f){bool caught=false;try{f();}catch(const std::invalid_argument&){caught=true;}assert(caught);}
NativeIndexedMesh Mesh() {
 NativeIndexedMesh m;
 m.original_vertex_stride=28;
 m.positions={{0,0,0},{1,0,0},{0,1,0}};
 m.triangle_list_indices={0,1,2};
 const float uv[3][2]={{0.f,1.f},{0.25f,0.5f},{1.f,0.f}};
 for(const auto& xy:uv) {
   F32(m.original_vertex_stream,0);F32(m.original_vertex_stream,0);F32(m.original_vertex_stream,0);
   F32(m.original_vertex_stream,xy[0]);F32(m.original_vertex_stream,xy[1]);
   U16(m.original_vertex_stream,0);U16(m.original_vertex_stream,0);U16(m.original_vertex_stream,0x7fff);U16(m.original_vertex_stream,0);
 }
 return m;
}
}
int main(){
 {
   // Reference fingerprint measured against the unmodified decoder from
   // main c6aecefe. Exercise all thirteen formats, both policies, varied
   // stream offsets/strides and malformed layout rejection.
   uint64_t hash=14695981039346656037ull;
   const auto mix=[&](uint32_t x){hash=(hash^x)*1099511628211ull;};
   uint32_t state=0x89123817u;
   const auto rnd=[&](){state^=state<<13;state^=state>>17;state^=state<<5;return state;};
   size_t accepted=0,rejected=0;
   for(auto encoding:{AttributeEncoding::BigFloat32,AttributeEncoding::BigFloat16,
       AttributeEncoding::BigUNorm16,AttributeEncoding::BigSNorm16,AttributeEncoding::BigSInt16,
       AttributeEncoding::BigUInt16,AttributeEncoding::BigUInt10_10_10,AttributeEncoding::BigSNorm10_10_10,
       AttributeEncoding::BigArgb8,AttributeEncoding::UNorm8,AttributeEncoding::SNorm8,
       AttributeEncoding::UInt8,AttributeEncoding::XdkBlendIndicesUInt8x4}) {
     for(unsigned trial=0;trial<100u;++trial) {
       const unsigned stride=4u*(1u+rnd()%48u),count=1u+rnd()%256u;
       const unsigned offset=rnd()%(stride+1u);
       const auto components=static_cast<uint8_t>(1u+rnd()%4u);
       std::vector<std::byte> bytes(stride*count);
       for(auto& b:bytes)b=std::byte(rnd());
       for(bool live:{false,true})try {
         const VerifiedAttributeLayout layout{offset,components,encoding};
         const auto values=live?DecodeRuntimeAttributeBytes(bytes,stride,count,layout):
             DecodeVerifiedAttributeBytes(bytes,stride,count,layout);
         ++accepted;
         for(const auto& v:values)for(float x:v)mix(std::bit_cast<uint32_t>(x));
       }catch(const std::invalid_argument&){++rejected;mix(0xdeadbeefu);}
     }
   }
   assert(accepted==1657u && rejected==943u && hash==0xea2a0199380792d7ull);
 }
 {
   // Exhaust all IEEE binary16 encodings. Finite values have an
   // independent arithmetic reference; special encodings retain sign,
   // exponent and the expanded payload, never a fabricated finite value.
   std::vector<std::byte> data;
   data.reserve(131072u);
   for(uint32_t raw=0;raw<65536u;++raw)U16(data,static_cast<uint16_t>(raw));
   const auto values=DecodeRuntimeAttributeBytes(data,4,32768u,{0,2,AttributeEncoding::BigFloat16});
   for(uint32_t raw=0;raw<65536u;++raw) {
     const uint32_t bits=std::bit_cast<uint32_t>(values[raw/2u][raw%2u]);
     const uint32_t exponent=(raw>>10u)&31u,fraction=raw&1023u,sign=(raw&32768u)<<16u;
     uint32_t expected=0;
     if(exponent==31u)expected=sign|0x7f800000u|(fraction<<13u);
     else {
       const float magnitude=exponent?std::ldexp(float(1024u+fraction),int(exponent)-25):
           std::ldexp(float(fraction),-24);
       expected=std::bit_cast<uint32_t>(magnitude)|sign;
     }
     assert(bits==expected && OriginalVertexHalfBits(static_cast<uint16_t>(raw))==expected);
   }
   std::vector<std::byte> floats;
   constexpr uint32_t patterns[]={0u,0x80000000u,1u,0x80000001u,0x7f800000u,
       0xff800000u,0x7fc00001u,0xff812345u,0x7f7fffffu,0xff7fffffu};
   for(auto bits:patterns)U32(floats,bits);
   const auto exact=DecodeRuntimeAttributeBytes(floats,4,std::size(patterns),
       {0,1,AttributeEncoding::BigFloat32});
   for(size_t i=0;i<std::size(patterns);++i) {
     assert(std::bit_cast<uint32_t>(exact[i][0])==patterns[i]);
     if(!OriginalVertexFloatFinite(patterns[i]))
       Reject([&]{(void)DecodeVerifiedAttributeBytes(
           std::span<const std::byte>(floats).subspan(i*4u,4u),4,1,{0,1,AttributeEncoding::BigFloat32});});
   }
   Reject([&]{(void)DecodeRuntimeAttributeBytes(floats,4,1,{0,1,AttributeEncoding::BigFloat32});});
 }
 {
   // #361 RDC: bone index 5 landed in w although the only weight
   // was x=1.  Do not change the byte order of unrelated UINT8 inputs.
   std::vector<std::byte> stream;
   U32(stream,0xff000000u);U32(stream,0x00000005u);
   U32(stream,0x238b0031u);U32(stream,0x1c001a0bu);
   const auto weights=DecodeVerifiedAttributeBytes(stream,8,2,{0,4,AttributeEncoding::UNorm8});
   const auto bones=DecodeVerifiedAttributeBytes(stream,8,2,{4,4,AttributeEncoding::XdkBlendIndicesUInt8x4});
   const auto generic=DecodeVerifiedAttributeBytes(stream,8,2,{4,4,AttributeEncoding::UInt8});
   assert((weights[0]==HostAttribute{1.f,0.f,0.f,0.f}));
   assert((bones[0]==HostAttribute{5.f,0.f,0.f,0.f}));
   assert((bones[1]==HostAttribute{11.f,26.f,0.f,28.f}));
   assert((generic[0]==HostAttribute{0.f,0.f,0.f,5.f}));
   assert((generic[1]==HostAttribute{28.f,0.f,26.f,11.f}));
   Reject([&]{(void)DecodeVerifiedAttributeBytes(stream,8,2,{4,3,AttributeEncoding::XdkBlendIndicesUInt8x4});});
 }
 {
   // The original MODELS.ARC declaration (type 0x11 / BLENDINDICES0) and
   // the live XDK declaration (0x1a2286) describe the same four source
   // bytes. Exact VB matching is byte-based, so both ingestion routes must
   // produce the same host uint4 lane order.
   NativeIndexedMesh source;
   source.original_vertex_stride=16;
   source.original_attribute_count=3;
   source.original_attribute_declarations={
       {std::byte{2},std::byte{0},std::byte{0},std::byte{12}},
       {std::byte{0x11},std::byte{2},std::byte{0},std::byte{16}},
       {std::byte{0},std::byte{5},std::byte{0},std::byte{0}}};
   source.positions.resize(3);
   constexpr uint32_t bone_words[]={0x00000005u,0x1c001a0bu,0x0c010203u};
   for(const auto word:bone_words) {
     U32(source.original_vertex_stream,0u);
     U32(source.original_vertex_stream,0u);
     U32(source.original_vertex_stream,0u);
     U32(source.original_vertex_stream,word);
   }
   const auto layouts=DecodeOriginalXboxAttributeLayouts(source);
   assert(layouts.size()==1 && layouts[0].original_byte_offset==12u &&
          layouts[0].components==4u &&
          layouts[0].encoding==AttributeEncoding::XdkBlendIndicesUInt8x4);
   const auto archive=DecodeVerifiedAttribute(source,layouts[0]);
   const auto live=DecodeRuntimeAttributeBytes(source.original_vertex_stream,16u,3u,layouts[0]);
   assert(archive==live);
   assert((archive[0]==HostAttribute{5.f,0.f,0.f,0.f}));
   assert((archive[1]==HostAttribute{11.f,26.f,0.f,28.f}));
   assert((archive[2]==HostAttribute{3.f,2.f,1.f,12.f}));
   const auto generic=DecodeVerifiedAttributeBytes(source.original_vertex_stream,16u,3u,
       {12u,4u,AttributeEncoding::UInt8});
   assert((generic[0]==HostAttribute{0.f,0.f,0.f,5.f}));
 }
 {
   NativeIndexedMesh source;
   source.original_vertex_stride=16;
   source.original_attribute_count=2;
   source.original_attribute_declarations={
       {std::byte{2},std::byte{0},std::byte{0},std::byte{12}},
       {std::byte{0},std::byte{5},std::byte{0},std::byte{0}}};
   source.positions.resize(16385);
   for(size_t i=0;i<source.positions.size();++i) {
     source.original_vertex_stream.resize(source.original_vertex_stream.size()+12);
     F32(source.original_vertex_stream,static_cast<float>(i%16384u));
   }
   const auto slots=DecodeOriginalXboxAttributeLayouts(source);
   assert(slots.size()==1 && slots[0].original_byte_offset==12 && slots[0].components==1);
   const auto values=DecodeVerifiedAttribute(source,slots[0]);
   assert(values[16383][0]==16383.f && values[16384][0]==0.f);
   source.original_vertex_stream.back()=std::byte{1};
   assert(DecodeOriginalXboxAttributeLayouts(source).empty());
 }

  {
    NativeIndexedMesh mesh;
    mesh.positions.resize(1);mesh.original_vertex_stride=4;
    auto word=[&](uint32_t v){
      mesh.original_vertex_stream.clear();U32(mesh.original_vertex_stream,v);
    };
    word(0x80007fffu);
    auto shorts=DecodeVerifiedAttribute(mesh,{0,2,AttributeEncoding::BigSInt16});
    assert(shorts.size()==1 && shorts[0][0]==-32768.f && shorts[0][1]==32767.f);
    word(1023u | (512u<<10) | (511u<<20));
    auto u=DecodeVerifiedAttribute(mesh,{0,3,AttributeEncoding::BigUInt10_10_10});
    assert(u[0][0]==1023.f && u[0][1]==512.f && u[0][2]==511.f);
    auto sn=DecodeVerifiedAttribute(mesh,{0,3,AttributeEncoding::BigSNorm10_10_10});
    assert(sn[0][0]==-1.f/511.f && sn[0][1]==-1.f && sn[0][2]==1.f);
  }
 // Synthetic vertex using the exact original 8206af98 normal offset
 // and 48-byte stride: FLOAT3 at byte 16, followed by color at byte 28.
 // Adjacent color bytes must not be interpreted as a fourth normal lane.
 {
   std::vector<std::byte> stream(16,std::byte{0});
   F32(stream,-.5f);F32(stream,-0.f);F32(stream,1.f);
   U32(stream,0x01020304u);stream.resize(48);
   const auto values=DecodeVerifiedAttributeBytes(stream,48,1,
       {16,3,AttributeEncoding::BigFloat32});
   assert(values.size()==1 && values[0][0]==-.5f && values[0][2]==1.f);
   assert(std::bit_cast<uint32_t>(values[0][1])==0x80000000u);
   assert(values[0][3]==0.f);
 }
 // Draw 85: D3DCOLOR at byte 16, stride 48. Its four bytes are
 // A,R,G,B in original BE storage; the scalar shader gets R,G,B,A
 // as normalized float bits, not signed components or a packed DWORD.
 {
   std::vector<std::byte> stream(16,std::byte{0});
   U32(stream,0x8040ff00u);stream.resize(48,std::byte{0x5a});
   const auto values=DecodeVerifiedAttributeBytes(stream,48,1,
       {16,4,AttributeEncoding::BigArgb8});
   assert(values.size()==1);
   assert((values[0]==std::array<float,4>{64.f/255.f,1.f,0.f,128.f/255.f}));
 }
 // Run 345 Draw 384, BuildingWithWindows/ForwardLightmap4:
 // declaration has a 192-byte stream (four 48-byte vertices). The
 // original capture contains layout/ownership, not raw vertex values;
 // synthetic unequal lanes detect swizzles and cross-attribute reads.
 {
   std::vector<std::byte> stream;
   for(unsigned i=0;i<4;++i) {
     F32(stream,float(i));F32(stream,-2.f);F32(stream,3.f);
     U32(stream,0xff000080u+i); // TANGENT0 offset 12
     U32(stream,0x8040ff00u+i); // NORMAL0 offset 16
     for(unsigned uv=0;uv<3;++uv) {
       U16(stream,0x3c00u);U16(stream,0xbc00u);
       U16(stream,0x3800u);U16(stream,0x0000u);
     }
     F32(stream,float(i+10u));
   }
   assert(stream.size()==192u);
   const auto position=DecodeVerifiedAttributeBytes(stream,48,4,
       {0,3,AttributeEncoding::BigFloat32});
   const auto tangent=DecodeVerifiedAttributeBytes(stream,48,4,
       {12,4,AttributeEncoding::BigArgb8});
   const auto normal=DecodeVerifiedAttributeBytes(stream,48,4,
       {16,4,AttributeEncoding::BigArgb8});
   const auto ordinal=DecodeVerifiedAttributeBytes(stream,48,4,
       {44,1,AttributeEncoding::BigFloat32});
   for(unsigned i=0;i<4;++i) {
     assert((position[i]==HostAttribute{float(i),-2.f,3.f,0.f}));
     assert((tangent[i]==HostAttribute{0.f,0.f,float(128u+i)/255.f,1.f}));
     assert((normal[i]==HostAttribute{64.f/255.f,1.f,float(i)/255.f,128.f/255.f}));
     assert((ordinal[i]==HostAttribute{float(i+10u),0.f,0.f,0.f}));
   }
   for(unsigned uv=0;uv<3;++uv) {
     const auto value=DecodeVerifiedAttributeBytes(stream,48,4,
         {20u+8u*uv,4,AttributeEncoding::BigFloat16});
     for(const auto& vertex:value)assert((vertex==HostAttribute{1.f,-1.f,.5f,0.f}));
   }
 }
 const auto m=Mesh();
 auto uv=DecodeVerifiedAttribute(m,{12,2,AttributeEncoding::BigFloat32});
 assert(uv.size()==3 && uv[1][0]==0.25f && uv[1][1]==0.5f && uv[1][2]==0);
 assert(DecodeVerifiedAttributeBytes(m.original_vertex_stream,m.original_vertex_stride,3,{12,2,AttributeEncoding::BigFloat32})==uv);
 const auto window=std::span<const std::byte>{m.original_vertex_stream}.subspan(28,28);
 assert(DecodeVerifiedAttributeBytes(window,28,1,{12,2,AttributeEncoding::BigFloat32})[0]==uv[1]);
 Reject([&]{(void)DecodeVerifiedAttributeBytes(window,28,2,{12,2,AttributeEncoding::BigFloat32});});
 Reject([&]{(void)DecodeVerifiedAttributeBytes(window,0,1,{12,2,AttributeEncoding::BigFloat32});});
 Reject([&]{(void)DecodeVerifiedAttributeBytes(window.first(27),28,1,{12,2,AttributeEncoding::BigFloat32});});
 auto n=DecodeVerifiedAttribute(m,{20,3,AttributeEncoding::BigSNorm16});
 assert(n.size()==3 && n[0][0]==0 && n[0][2]==1.0f);
 auto byte=DecodeVerifiedAttribute(m,{25,1,AttributeEncoding::UInt8});
 assert(byte.size()==3 && byte[0][0]==255.f);
 auto half=m;
 // +1.0 (0x3c00), -1.0 (0xbc00) in BE IEEE-754 binary16.
 half.original_vertex_stream[12]=std::byte(0x3c);half.original_vertex_stream[13]=std::byte(0x00);
 half.original_vertex_stream[14]=std::byte(0xbc);half.original_vertex_stream[15]=std::byte(0x00);
 auto values=DecodeVerifiedAttribute(half,{12,2,AttributeEncoding::BigFloat16});
 assert(values[0][0]==1 && values[0][1]==-1);
 half.original_vertex_stream[12]=std::byte(0x7c);half.original_vertex_stream[13]=std::byte(0x00);
 Reject([&]{(void)DecodeVerifiedAttribute(half,{12,2,AttributeEncoding::BigFloat16});});
 Reject([&]{(void)DecodeVerifiedAttribute(m,{26,2,AttributeEncoding::BigFloat32});});
 Reject([&]{(void)DecodeVerifiedAttribute(m,{12,0,AttributeEncoding::BigFloat32});});
 Reject([&]{(void)DecodeVerifiedAttribute(m,{12,2,static_cast<AttributeEncoding>(255)});});
 auto broken=m;broken.original_vertex_stream.pop_back();
 Reject([&]{(void)DecodeVerifiedAttribute(broken,{12,2,AttributeEncoding::BigFloat32});});
}
