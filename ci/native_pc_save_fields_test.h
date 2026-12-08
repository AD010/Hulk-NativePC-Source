#pragma once
#include "../native_port/src/native_pc_save_fields.h"
#include <cassert>
#include <random>
#include <map>
#include <cstring>
#include <fstream>

inline void TestNativePcSaveFields() {
  using namespace hulk::save::fields;
  std::mt19937 rng(0x4c09d0u);
  for(unsigned n=0;n<4096u;++n) {
    std::vector<Field> state;
    const auto count=n%65u;
    for(unsigned i=0;i<count;++i) {
      const auto type=static_cast<Type>(rng()%3u);
      state.push_back({i*17u+1u,type,type==Type::Bool?uint32_t(rng()%2u):uint32_t(rng())});
    }
    auto encoded=EncodePc(state);
    assert(encoded && encoded->size()==state.size()*8u && DecodePc(*encoded,state)==state);
    for(size_t i=0;i<state.size();++i) {
      const auto& f=state[i];
      for(unsigned j=0;j<4u;++j) {
        assert((*encoded)[8u*i+j]==std::byte((f.id>>(8u*j))&255u));
        assert((*encoded)[8u*i+4u+j]==std::byte((f.bits>>(8u*j))&255u));
      }
      if(f.type==Type::Bool) {
        (*encoded)[8u*i+5u]=std::byte{0xaa};(*encoded)[8u*i+6u]=std::byte{0xbb};(*encoded)[8u*i+7u]=std::byte{0xcc};
      }
    }
    assert(DecodePc(*encoded,state)==state);
    if(!state.empty()) {
      auto bad=*encoded;bad[0]^=std::byte{1};assert(!DecodePc(bad,state));
      assert(!DecodePc(std::span<const std::byte>(*encoded).first(encoded->size()-1u),state));
      state[0].type=static_cast<Type>(99u);assert(!EncodePc(state));
    }
  }
  const std::array<Field,1> invalid{{{1u,Type::Bool,2u}}};
  assert(!EncodePc(invalid));
  const std::array<Field,2> duplicate{{{1u,Type::Int,3u},{1u,Type::Float,4u}}};
  assert(!EncodePc(duplicate));
}

// Optional private mapped USA image. Pin the actual instruction bytes;
// fixture models only registry state (does not execute PPC or game code).
inline void TestNativePcSaveFieldCapture(const char* mapped_path) {
  using namespace hulk::save::fields;
  std::ifstream in(mapped_path,std::ios::binary|std::ios::ate);
  assert(in);const auto length=in.tellg();assert(length==21594112);
  std::vector<std::byte> image(static_cast<size_t>(length));in.seekg(0);
  assert(in.read(reinterpret_cast<char*>(image.data()),static_cast<std::streamsize>(image.size())));
  constexpr std::array<uint32_t,4> heads{0x82e53b18u,0x82e53b30u,0x82e53b68u,0x82e53b78u};
  std::mt19937 rng(0x822fc298u);
  for(unsigned n=0;n<1024u;++n) {
    std::map<uint32_t,std::byte> memory;
    const auto put=[&](uint32_t at,uint32_t word) {
      for(unsigned j=0;j<4u;++j)memory[at+j]=std::byte((word>>(8u*(3u-j)))&255u);
    };
    Tables expected;
    uint32_t next_node=0x10000000u;
    for(size_t t=0;t<heads.size();++t) {
      const auto count=(n+t)%17u;
      put(heads[t],count?next_node:0u);
      for(unsigned j=0;j<count;++j) {
        const auto node=next_node,object=node+32u;next_node+=64u;
        const auto id=uint32_t(j*31u+t+1u);const auto type=static_cast<Type>(rng()%3u);
        const auto bits=type==Type::Bool?uint32_t(rng()%2u):uint32_t(rng());
        put(node+16u,j+1u==count?0u:next_node);put(node+20u,id);put(node+24u,object);
        put(object,type==Type::Bool?(bits<<24u)|0x123456u:bits);
        put(object+4u,id);put(object+8u,0u);put(object+12u,static_cast<uint32_t>(type));
        expected[t].push_back({id,type,bits});
      }
    }
    const auto read=[&](uint32_t at,std::byte* out,size_t size) {
      if(at>=0x82000000u && uint64_t(at)-0x82000000u+size<=image.size() && !memory.contains(at)) {
        std::memcpy(out,image.data()+at-0x82000000u,size);return true;
      }
      for(size_t i=0;i<size;++i) {
        auto it=memory.find(at+uint32_t(i));if(it==memory.end())return false;out[i]=it->second;
      }
      return true;
    };
    auto captured=CaptureUsa(read);assert(captured && *captured==expected);
    for(const auto& table:*captured) {const auto pc=EncodePc(table);assert(pc && DecodePc(*pc,table)==table);}
    // Incorrect image signature, mismatched tree key, and cyclic list.
    auto bad_read=[&](uint32_t at,std::byte* out,size_t size){if(!read(at,out,size))return false;if(at==0x822fc298u)out[0]^=std::byte{1};return true;};
    assert(!CaptureUsa(bad_read));
    put(0x10000000u+20u,0xffffffffu);assert(!CaptureUsa(read));
    unsigned first=0;while(expected[first].empty())++first;
    put(0x10000000u+20u,expected[first][0].id);
    assert(CaptureUsa(read)==captured);
    put(0x10000000u+16u,0x10000000u);assert(!CaptureUsa(read));
  }
}
