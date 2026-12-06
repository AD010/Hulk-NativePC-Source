#pragma once
#include "../native_port/src/eor_engine_texture_identity.h"
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace hulk::eor::tests {
inline void TestEngineTextureIdentity() {
  using namespace hulk::eor::native;
  const auto check=[](bool ok){if(!ok)throw std::runtime_error("Engine texture identity mismatch");};
  std::array<std::byte,1024> mem{};
  const auto word=[&](uint32_t at,uint32_t v){for(unsigned i=0;i<4;++i)mem[at+i]=std::byte((v>>(24-8*i))&255u);};
  uint32_t hole=0;
  unsigned reads=0;
  const auto read=[&](uint32_t at,std::byte* dst,size_t n){
    ++reads;
    if(uint64_t(at)+n>mem.size() || (hole && at<=hole && uint64_t(at)+n>hole))return false;
    std::memcpy(dst,mem.data()+at,n);return true;
  };
  constexpr uint32_t asset=32,peer=64,wrapper=256,other=320,resource=0xf4142000u;
  const auto make=[&](uint32_t a,uint32_t w,uint32_t r,uint32_t h){
    word(a,0x82070CB8u);word(a+12,h);word(a+20,w);if(w)word(w+24,r);
  };
  uint64_t cases=0;
  // Independently vary both live objects, wrapper binding, hash and read
  // failures. Keep the previously observed records fixed to detect reuse.
  const std::array<EngineTextureIdentity,2> observed{{
      {asset,wrapper,resource,1},{peer,other,resource,1}}};
  for(uint32_t v=0;v<16;++v)for(uint32_t w=0;w<16;++w)for(uint32_t fault=0;fault<5;++fault) {
    const auto setup=[&](uint32_t a,uint32_t p,uint32_t bits){
      make(a,(bits&2)?p:0,(bits&4)?resource:resource+4,(bits&8)?1u:2u);
      if(!(bits&1))word(a,0);
    };
    setup(asset,wrapper,v);setup(peer,other,w);
    hole=fault==1?asset:fault==2?peer:fault==3?wrapper+24:fault==4?other+24:0;
    const auto oracle=[&](uint32_t bits,uint32_t a,uint32_t p){
      if(hole==a)return -1;
      if((bits&3)!=3)return 0;
      if(hole==p+24)return -1;
      if(!(bits&4))return 0;
      return (bits&8)?1:-1;
    };
    const int x=oracle(v,asset,wrapper),y=oracle(w,peer,other);
    const auto result=FindObservedEngineTexture(resource,observed,read);
    const bool expected=x>=0 && y>=0 && (x||y);
    check(bool(result)==expected && (!result || result->asset==(y?peer:asset)));++cases;
  }
  hole=0;make(asset,wrapper,resource,1);make(peer,other,resource,1);
  check(ObserveEngineTexture(asset,read).identity==observed[0]);++cases;
  word(peer+12,0);check(!FindObservedEngineTexture(resource,observed,read));++cases;
  word(peer+12,1);word(peer+20,0xfffffff0u);
  check(ObserveEngineTexture(peer,read).status==EngineTextureStatus::Unreadable);++cases;
  check(!FindObservedEngineTexture(resource,observed,read));++cases;
  reads=0;check(ObserveEngineTexture(0xfffffff0u,read).status==EngineTextureStatus::Unreadable && reads==0);++cases;
  reads=0;check(ObserveEngineTexture(0,read).status==EngineTextureStatus::Unreadable && reads==0);++cases;
  make(peer,other,0,1);check(FindObservedEngineTexture(resource,observed,read)==observed[0]);++cases;
  std::cout<<cases<<" engine texture identity comparisons\n";
}
} // namespace hulk::eor::tests
