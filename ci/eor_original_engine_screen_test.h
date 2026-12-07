#pragma once
#include "../native_port/src/eor_original_engine_screen.h"
#include <cstdlib>
#include <iostream>
#include <map>

namespace hulk::eor::tests::engine_screen {
using namespace hulk::eor::xdk;
inline void Check(bool value){if(!value)std::abort();}
inline void Test(){
  std::map<uint32_t,std::byte> mem;
  const auto put=[&](uint32_t a,uint32_t v) {
    for(unsigned n=0;n<4u;++n)mem[a+n]=std::byte((v>>(24u-8u*n))&255u);
  };
  unsigned reads=0,fail_read=0,change_read=0;
  const auto read=[&](uint32_t a,std::byte* dst,size_t size) {
    ++reads;
    if(reads==fail_read)return false;
    if(reads==change_read)put(kOriginalEngineScreenSize,17u);
    for(size_t n=0;n<size;++n){
      const auto it=mem.find(a+static_cast<uint32_t>(n));
      if(it==mem.end())return false;
      dst[n]=it->second;
    }
    return true;
  };
  constexpr uint32_t owner=0x10000u,device=0x40002880u;
  const auto seed=[&](uint32_t w,uint32_t h) {
    mem.clear();reads=fail_read=change_read=0;
    put(kOriginalEngineRendererSingleton,owner);
    put(owner,kOriginalEngineRendererVtable);
    put(owner+1216u,1u);put(owner+1220u,device);
    put(kOriginalEngineScreenSize,w);put(kOriginalEngineScreenSize+4u,h);
  };
  uint32_t rng=1u;
  for(unsigned i=0;i<10000u;++i){
    rng=rng*1664525u+1013904223u;const auto w=(rng&8191u)+1u;
    rng=rng*1664525u+1013904223u;const auto h=(rng&8191u)+1u;
    seed(w,h);
    Check(ReadOriginalEngineScreen(device,read)==OriginalEngineScreen{owner,device,w,h});
    Check(reads==8u);
    Check(!ReadOriginalEngineScreen(device+4u,read));
    Check(!ReadOriginalEngineScreen(device+1u,read));
    Check(!ReadOriginalEngineScreen(0u,read));
  }
  for(unsigned i=1;i<=8u;++i){seed(1280u,720u);fail_read=i;Check(!ReadOriginalEngineScreen(device,read));}
  seed(1280u,720u);change_read=7;Check(!ReadOriginalEngineScreen(device,read));
  seed(1280u,720u);put(owner,0x82000000u);Check(!ReadOriginalEngineScreen(device,read));
  seed(1280u,720u);put(owner+1216u,0u);Check(!ReadOriginalEngineScreen(device,read));
  seed(1280u,720u);put(kOriginalEngineRendererSingleton,0xffffff00u);Check(!ReadOriginalEngineScreen(device,read));
  seed(1280u,720u);put(kOriginalEngineRendererSingleton,owner+1u);Check(!ReadOriginalEngineScreen(device,read));
  seed(0u,720u);Check(!ReadOriginalEngineScreen(device,read));
  seed(1280u,8193u);Check(!ReadOriginalEngineScreen(device,read));
  std::cout<<"10000 engine screen observations, wrong device, interrupted read and mutation checks passed\n";
}
} // namespace hulk::eor::tests::engine_screen
