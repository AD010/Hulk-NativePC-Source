#pragma once
#include "eor_allocator_pool_core.h"
#include "eor_original_vm_pool_sweep.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmPoolCompatibility(){
  using U=std::uint32_t;
  using hulk::eor::allocator::Pool;
  using hulk::eor::source_fields::TrimOriginalVmPoolStorage;
  struct Ops{
    std::map<U,U> mem;
    std::vector<U> freed;
    U ReadWord(U p){return mem.at(p);}
    void WriteWord(U p,U v){mem.at(p)=v;}
    void Free(U p){freed.push_back(p);}
    void ReleaseVmRawAllocation(U p){Free(p);}
  };
  const auto check=[](bool ok){if(!ok)std::abort();};
  constexpr U source=0x1000u;
  U rng=0x5600cafeu;
  const auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
  for(U trial=0;trial<1024u;++trial){
    const U stride=trial%8u==0u?128u:4u+(random()%511u)*4u;
    const U cap=4088u/stride;
    std::vector<U> pages={0x4004u,0x8000u,0xa080u,0xe000u};
    if(trial%3u==1u)pages={0x4000u,0x8000u,0xa000u,0xe000u};
    if(trial%3u==2u)pages={0x4004u,0x8008u,0xa080u,0xe004u};
    for(std::size_t j=pages.size();j>1u;--j)std::swap(pages[j-1],pages[random()%j]);
    Ops a;Pool native;native.stride=stride;native.pages=pages.front();
    std::vector<U> blocks;
    for(std::size_t i=0;i<pages.size();++i){
      const U p=pages[i];a.mem[p]=i+1u<pages.size()?pages[i+1u]:0u;a.mem[p+4u]=0xdeadbeefu;
      const U count=trial%8u==0u?cap:random()%(cap+1u);native.live+=cap-count;
      for(U j=0;j<count;++j)blocks.push_back(p+4096u-(j+1u)*stride);
    }
    for(std::size_t j=blocks.size();j>1u;--j)std::swap(blocks[j-1],blocks[random()%j]);
    for(std::size_t i=0;i<blocks.size();++i)a.mem[blocks[i]]=i+1u<blocks.size()?blocks[i+1u]:0u;
    native.free_head=blocks.empty()?0u:blocks.front();Ops b=a;
    b.mem[source]=native.free_head;b.mem[source+4u]=native.pages;b.mem[source+8u]=stride;b.mem[source+12u]=native.live;
    TrimOriginalVmPoolStorage(source,b);native.Trim(a);
    check(native.free_head==b.mem.at(source)&&native.pages==b.mem.at(source+4u)&&native.live==b.mem.at(source+12u));
    check(a.freed==b.freed);
    for(const auto& [p,v]:a.mem)check(v==b.mem.at(p));
  }
}
