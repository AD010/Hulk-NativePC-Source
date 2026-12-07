#pragma once
#include "../native_port/src/eor_engine_index_allocation.h"
#include <array>
#include <stdexcept>
#include <iostream>
#include <random>
namespace hulk::eor::tests {
using namespace hulk::eor::native;
inline void CheckEngineIndex(bool ok) { if(!ok) throw std::runtime_error("Engine index differential mismatch"); }
// Independent per-byte permutation, no shared offset calculation.
inline std::optional<uint32_t> ReferenceEngineIndex(const EngineIndexAllocation& a,std::span<const std::byte> raw,uint32_t i) {
 if(!a.object || (a.element_bytes!=2 && a.element_bytes!=4) || a.endian>3 || !a.address || !a.bytes || a.address%a.element_bytes || a.bytes%a.element_bytes || a.bytes!=raw.size() || uint64_t(a.address)+a.bytes>0x100000000ull || i>=a.bytes/a.element_bytes)return {};
 constexpr uint32_t perm[]={0,1,3,2};
 uint32_t v=0;
 for(uint32_t b=0;b<a.element_bytes;++b){
  auto x=(uint64_t(a.address)+uint64_t(i)*a.element_bytes+b)^perm[a.endian];
  if(x<a.address || x>=uint64_t(a.address)+a.bytes)return {};
  v|=std::to_integer<uint32_t>(raw[x-a.address])<<(8*b);
 }
 return v;
}
inline void TestEngineIndexAllocation(){
 std::mt19937 rng(0x82676288u); uint64_t values=0,ranges=0;
 std::array<std::byte,64> data{};
 for(auto& x:data)x=std::byte(rng()&255u);
 for(uint32_t w:{2u,4u})for(uint32_t e=0;e<4;++e)
 for(uint32_t n=1;n<=32;++n)for(uint32_t phase:{0u,2u,4u,6u})for(uint32_t top:{0u,1u}){
  const auto bytes=n*w;if(bytes>data.size())continue;
  const uint32_t addr=top?0xfffffff0u+phase:0x4000u+phase;
  EngineIndexAllocation a{1,addr,bytes,w,e};
  auto raw=std::span(data).first(bytes);
  for(uint32_t i=0;i<=n+1;++i){CheckEngineIndex(ReadEngineIndex(a,raw,i)==ReferenceEngineIndex(a,raw,i));++values;}
  for(uint32_t first=0;first<=n+1;++first)for(uint32_t count=0;count<=n+1;++count){
   bool expected=count!=0 && uint64_t(first)+count<=n;
   if(expected)for(uint32_t i=0;i<count;++i)if(!ReferenceEngineIndex(a,raw,first+i)){expected=false;break;}
   CheckEngineIndex(EngineIndexRangeFits(a,first,count)==expected);++ranges;
  }
  auto d=DecodeEngineIndexAllocation(1,(w==4?0x80000000u:0u)|(e<<29),addr,bytes);
  CheckEngineIndex(bool(d)==ValidEngineIndexAllocation(a));
 }
 CheckEngineIndex(!DecodeEngineIndexAllocation(0,0,4,4));
 CheckEngineIndex(!EngineIndexRangeFits({1,4,4,2,0},UINT32_MAX,2));
 // Independent byte encoding oracle for the single-origin native fast
 // path. Test every possible index16 value and the full-width index32
 // boundaries, both byte orders, unaligned spans and all corrupt lanes.
 uint64_t linear=0;
 for(uint32_t width:{2u,4u})for(bool big:{false,true}) {
  for(uint32_t v=0;v<=65535u;++v) {
   const std::array<uint32_t,2> expected{v,width==2u?65535u-v:0xffffffffu-v};
   std::array<std::byte,9> encoded{};
   const auto bytes=std::span(encoded).subspan(1,2u*width);
   for(size_t i=0;i<expected.size();++i)
    for(uint32_t j=0;j<width;++j)
     bytes[i*width+j]=std::byte((expected[i]>>(8u*(big?width-j-1u:j)))&255u);
   CheckEngineIndex(MatchesLinearEngineIndexWindow(bytes,expected,width,big));++linear;
   for(auto& lane:bytes) {
    lane^=std::byte{1};
    CheckEngineIndex(!MatchesLinearEngineIndexWindow(bytes,expected,width,big));++linear;
    lane^=std::byte{1};
   }
   CheckEngineIndex(!MatchesLinearEngineIndexWindow(bytes.first(bytes.size()-1),expected,width,big));++linear;
  }
 }
 const std::array<std::byte,2> zero{};
 const std::array<uint32_t,1> overflow{65536u};
 CheckEngineIndex(!MatchesLinearEngineIndexWindow(zero,overflow,2u,false));
 CheckEngineIndex(!MatchesLinearEngineIndexWindow(zero,overflow,0u,false));
 CheckEngineIndex(!MatchesLinearEngineIndexWindow({}, {},2u,false));
 std::cout<<values<<" element comparisons, "<<ranges<<" range comparisons, "
          <<linear<<" exact linear index comparisons\n";
}
} // namespace hulk::eor::tests
