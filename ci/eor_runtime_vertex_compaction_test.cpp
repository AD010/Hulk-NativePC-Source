#include "../native_port/src/eor_runtime_vertex_compaction.h"
#include "../native_port/src/eor_original_linearized_draw.h"
#include "../native_port/src/eor_host_vertex_layout.h"
#include "../native_port/src/eor_spirv_vertex_float_bits.h"
#include <cstdlib>
#include <iostream>
using namespace hulk::eor::gpu::live;
static void Check(bool ok){if(!ok)std::abort();}
namespace linearized_test {
namespace xdk=hulk::eor::xdk;
static std::optional<LinearizedOriginalDraw> Reference(std::span<const uint32_t> a,uint32_t p,uint32_t v,uint32_t first) {
  const auto n=xdk::OriginalTriangleListIndexCount(p,v);
  if(!n || *n>a.size() || uint64_t(first)+v>uint64_t(UINT32_MAX)+1u)return {};
  for(size_t i=0;i<=a.size()-*n;++i) {
    const int64_t base=int64_t(first)-a[i];
    if(base<INT32_MIN || base>INT32_MAX)continue;
    bool ok=true;
    for(uint32_t j=0;j<*n;++j)
      if(int64_t(a[i+j])+base!=int64_t(first)+xdk::OriginalTriangleListSourcePosition(p,j)){ok=false;break;}
    if(ok)return LinearizedOriginalDraw{static_cast<uint32_t>(i),*n,static_cast<int32_t>(base)};
  }
  return {};
}
static void Run(){
  uint32_t rng=0x5e4100a1u;
  const auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  for(uint32_t t=0;t<20000u;++t) {
    const uint32_t p=t&1u?4u:6u;
    const uint32_t v=p==4u?3u*(1u+next()%80u):3u+next()%80u;
    const auto n=*xdk::OriginalTriangleListIndexCount(p,v);
    const uint32_t first=(t%5u==0)?UINT32_MAX-v+1u:next()%4096u;
    std::vector<uint32_t> a(n+next()%120u);
    for(auto& i:a)i=next()%800u;
    const size_t at=next()%(a.size()-n+1u);
    const uint32_t seed=t%7u==0?UINT32_MAX-v+1u:next()%4096u;
    if(t%3u!=0)for(uint32_t j=0;j<n;++j)a[at+j]=seed+xdk::OriginalTriangleListSourcePosition(p,j);
    if(t%11u==0)a[at+n-1u]^=1u;
    Check(FindOriginalLinearizedIndexWindow(a,p,v,first)==Reference(a,p,v,first));
  }
  // The first translated match exceeds signed-base range; the second is valid.
  std::vector<uint32_t> a(60);
  for(uint32_t i=0;i<30u;++i){a[i]=UINT32_MAX-29u+i;a[i+30u]=i+100u;}
  const auto match=FindOriginalLinearizedIndexWindow(a,4,30,0);
  Check(match && match->first==30 && match->base==-100);
  // Long repeated prefixes with only the final delta wrong.
  std::vector<uint32_t> b(200000);for(uint32_t i=0;i<b.size();++i)b[i]=i%8191u;
  Check(!FindOriginalLinearizedIndexWindow(b,4,8193,0));
  Check(!FindOriginalLinearizedIndexWindow(a,5,30,0));
  Check(!FindOriginalLinearizedIndexWindow(a,4,30,UINT32_MAX));
  Check(!FindOriginalLinearizedIndexWindow(a,4,0,0));
  std::cout<<"20000 differential cases, signed-base boundary and long negative case PASS\n";
}
} // namespace linearized_test

int main(){
  linearized_test::Run();
  // The old generic sequence/compaction path is the differential oracle.
  // Cover the full unsigned vertex range, including a last vertex at UINT32_MAX.
  uint32_t linear_rng=0x9e3779b9u;
  for(uint32_t trial=0;trial<8192u;++trial) {
    const uint32_t count=1u+trial%1024u;
    linear_rng=linear_rng*1664525u+1013904223u;
    const uint32_t first=trial%4u==0 ? UINT32_MAX-count+1u :
        static_cast<uint32_t>(uint64_t(linear_rng)%(uint64_t(UINT32_MAX)-count+2u));
    std::vector<uint32_t> reference;
    reference.reserve(count);
    for(uint32_t i=0;i<count;++i)reference.push_back(first+i);
    const auto expected=CompactRuntimeIndices(reference);
    std::vector<uint32_t> sequence{99u,100u};
    const auto actual=LinearRuntimeIndices(first,count,sequence);
    Check(actual==expected && sequence==reference);
  }
  std::vector<uint32_t> maximum;
  auto largest=LinearRuntimeIndices(UINT32_MAX-1048575u,1048576u,maximum);
  Check(largest.front()==UINT32_MAX-1048575u && largest.back()==UINT32_MAX &&
        maximum.front()==0u && maximum.back()==1048575u);
  for(auto invalid: {std::array<uint32_t,2>{0u,0u}, {0u,1048577u},
      {UINT32_MAX,2u}, {UINT32_MAX-1048574u,1048576u}}) {
    std::vector<uint32_t> untouched{123u};
    bool failed=false;
    try{(void)LinearRuntimeIndices(invalid[0],invalid[1],untouched);}
    catch(const std::invalid_argument&){failed=true;}
    Check(failed && untouched==std::vector<uint32_t>{123u});
  }
  std::cout<<"8192 linear sequence differentials and overflow boundaries PASS\n";
  using hulk::eor::gpu::OriginalVertexStorageKind;
  for(bool runtime:{false,true}) {
    Check(OriginalVertexStorageKind(1,1,true,runtime,false)==3);
    Check(OriginalVertexStorageKind(2,2,true,runtime,false)==3);
    Check(OriginalVertexStorageKind(3,9,true,runtime,false)==4);
    Check(OriginalVertexStorageKind(4,4,false,runtime,false)==3);
    Check(OriginalVertexStorageKind(3,9,false,runtime,false)==UINT32_MAX);
    Check(OriginalVertexStorageKind(4,4,true,runtime,false)==UINT32_MAX);
  }
  // Minimal instruction-level fixtures exercise the same reflection proof
  // as the authenticated private bank test (not executable GPU modules).
  std::vector<uint32_t> carrier{
      0x07230203u,0x00010000u,0u,32u,0u,
      (4u<<16)|21u,1u,32u,0u, // uint
      (3u<<16)|22u,2u,32u, // float
      (4u<<16)|23u,3u,1u,4u, // uint4
      (4u<<16)|23u,4u,2u,4u, // float4
      (4u<<16)|32u,5u,1u,3u, // Input pointer to uint4
      (4u<<16)|59u,5u,6u,1u,
      (4u<<16)|71u,6u,30u,2u,
      (4u<<16)|61u,3u,7u,6u,
      (4u<<16)|124u,4u,8u,7u};
  uint32_t declared_bits=0;
  Check(ScalarNormalTangentFloatBitcastMask(carrier,&declared_bits)==4u && declared_bits==4u);
  auto wrong=carrier;wrong[wrong.size()-4]=(4u<<16)|83u; // no bitcast
  Check(ScalarNormalTangentFloatBitcastMask(wrong,&declared_bits)==0u && declared_bits==4u);
  wrong=carrier;wrong[wrong.size()-3]=3u; // uint4 instead of float4
  Check(ScalarNormalTangentFloatBitcastMask(wrong)==0u);
  wrong=carrier;wrong.pop_back();
  Check(ScalarNormalTangentFloatBitcastMask(wrong,&declared_bits)==0u && declared_bits==0u);
  // The same source declaration can feed NORMAL0 or TANGENT0. Test
  // both bit locations, without treating an integer-only input as float.
  auto normal_carrier=carrier;
  normal_carrier[normal_carrier.size()-9]=1u;
  Check(ScalarNormalTangentFloatBitcastMask(normal_carrier,&declared_bits)==2u && declared_bits==2u);
  wrong=carrier;wrong[5]=21u; // invalid instruction length
  Check(ScalarNormalTangentFloatBitcastMask(wrong)==0u);
  Check(OriginalVertexStorageKind(0,0,false,false,false)==0);
  Check(OriginalVertexStorageKind(0,0,false,true,false)==3);
  Check(OriginalVertexStorageKind(0,0,true,false,false)==UINT32_MAX);
  Check(OriginalVertexStorageKind(0,0,false,false,true)==3);
  Check(OriginalVertexStorageKind(1,1,true,false,true)==UINT32_MAX);
  std::vector<uint32_t> indices{10000000,2,10000000,9,2,9};
  const auto old=indices;
  auto owners=CompactRuntimeIndices(indices);
  Check(owners==std::vector<uint32_t>({2,9,10000000}));
  for(size_t i=0;i<indices.size();++i)Check(owners.at(indices[i])==old[i]);
  std::vector<std::byte> bytes(400);
  for(size_t i=0;i<bytes.size();++i)bytes[i]=std::byte(i%251);
  auto gather=GatherRuntimeVertexBytes(bytes,16,320,16,std::array<uint32_t,3>{0,7,19});
  Check(gather.size()==48);
  for(size_t i=0;i<3;++i)for(size_t j=0;j<16;++j)
    Check(gather[i*16+j]==bytes[16+std::array<uint32_t,3>{0,7,19}[i]*16+j]);
  auto contiguous=GatherRuntimeVertexBytes(bytes,16,320,16,std::array<uint32_t,3>{3,4,5});
  Check(std::equal(contiguous.begin(),contiguous.end(),bytes.begin()+64));
  const auto view=ContiguousRuntimeVertexBytes(bytes,16,320,16,std::array<uint32_t,3>{3,4,5});
  Check(view && view->data()==bytes.data()+64 && view->size()==48);
  Check(!ContiguousRuntimeVertexBytes(bytes,16,320,16,std::array<uint32_t,3>{0,7,19}));
  bool rejected=false;
  try{(void)GatherRuntimeVertexBytes(bytes,16,320,16,std::array<uint32_t,1>{20});}
  catch(const std::invalid_argument&){rejected=true;}
  Check(rejected);
  rejected=false;
  try{(void)GatherRuntimeVertexBytes(bytes,16,320,16,std::array<uint32_t,3>{2,2,4});}
  catch(const std::invalid_argument&){rejected=true;}
  Check(rejected);
  Check(VerifiedRuntimeNormalTangentBits(1,4,0x1a2186,4));
  Check(VerifiedRuntimeNormalTangentBits(2,4,0x1a2186,4));
  Check(VerifiedRuntimeNormalTangentBits(1,4,0x2a23b9,3));
  Check(!VerifiedRuntimeNormalTangentBits(2,4,0x2a23b9,3));
  Check(VerifiedRuntimeNormalTangentBits(2,4,0x2a23b9,3,true));
  Check(VerifiedRuntimeNormalTangentBits(1,4,0x1a23a6,4,true));
  Check(VerifiedRuntimeNormalTangentBits(2,4,0x1a23a6,4,true));
  Check(!VerifiedRuntimeNormalTangentBits(2,4,0x1a23a6,4,false));
  Check(!VerifiedRuntimeNormalTangentBits(2,3,0x1a23a6,4,true));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x1a23a6,3,true));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x2a2187,3,true));
  Check(!VerifiedRuntimeNormalTangentBits(2,4,0x1a2286,4,true));
  Check(!VerifiedRuntimeNormalTangentBits(9,4,0x1a23a6,4,true));
  Check(!VerifiedRuntimeNormalTangentBits(1,3,0x2a23b9,3));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x2a23b9,4));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x2a2187,3));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x1a2286,4));
  Check(!VerifiedRuntimeNormalTangentBits(9,4,0x2a23b9,3));
  // Exact Draw 85 packed D3DCOLOR, live NORMAL0 semantic.
  Check(VerifiedRuntimeNormalTangentBits(1,4,0x182886,4,true));
  Check(VerifiedRuntimeNormalTangentBits(2,4,0x182886,4,true));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x182886,4,false));
  Check(!VerifiedRuntimeNormalTangentBits(1,3,0x182886,4,true));
  Check(!VerifiedRuntimeNormalTangentBits(1,4,0x182886,3,true));
  Check(!VerifiedRuntimeNormalTangentBits(9,4,0x182886,4,true));
  // Sparse/duplicate ascending values, including the largest index.
  std::vector<uint32_t> ascending{0,0,15,UINT32_MAX-1u,UINT32_MAX,UINT32_MAX};
  Check(CompactRuntimeIndices(ascending)==
      std::vector<uint32_t>({0,15,UINT32_MAX-1u,UINT32_MAX}));
  Check(ascending==std::vector<uint32_t>({0,0,1,2,3,3}));
  std::vector<uint32_t> dense(65536);
  for(uint32_t i=0;i<dense.size();++i)dense[i]=i+100u;
  const auto dense_owners=CompactRuntimeIndices(dense);
  for(uint32_t i=0;i<dense.size();++i)Check(dense[i]==i && dense_owners[i]==i+100u);
  const auto normal=RuntimeFloatAttributeBits({-.5f,0.f,1.f,1.f});
  Check((normal==std::array<uint32_t,4>{0xbf000000u,0u,0x3f800000u,0x3f800000u}));
  for(int v=-128;v<=127;++v){
    const float x=std::max(-1.f,float(v)/127.f);
    const auto bits=RuntimeFloatAttributeBits({x,-x,0.f,1.f});
    Check(std::bit_cast<float>(bits[0])==x && std::bit_cast<float>(bits[1])==-x);
    Check(bits[2]==0u && bits[3]==0x3f800000u);
  }
  uint32_t rng=12345;
  for(unsigned trial=0;trial<10000;++trial){
    std::vector<uint32_t> seq(3u+trial%127u);
    for(auto& i:seq){rng=rng*1664525u+1013904223u;i=(rng>>8)%50000u;}
    const auto original=seq;
    auto compact=CompactRuntimeIndices(seq);
    Check(compact.size()<=seq.size());
    for(size_t i=0;i<seq.size();++i)Check(compact.at(seq[i])==original[i]);
  }
  std::cout<<"Runtime vertex ownership, sparse compaction and normal/tangent bits PASS\n";
}
