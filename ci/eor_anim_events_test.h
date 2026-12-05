#pragma once
#include "eor_anim_events.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationEvents() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<std::uint32_t,std::uint32_t> words;
    std::vector<std::uint32_t> freed;
    std::uint32_t next=0xa000u;
    bool fail=false;
    std::uint32_t ReadWord(std::uint32_t addr){return words.at(addr);}
    std::uint32_t ReadByte(std::uint32_t addr){return words.at(addr);}
    void WriteWord(std::uint32_t addr,std::uint32_t value){words[addr]=value;}
    std::uint32_t AllocateBlock(std::uint32_t size,std::uint32_t bucket){
      if(size!=12u||bucket!=12u)std::abort();
      if(fail)return 0u;
      const auto result=next;next+=16u;return result;
    }
    void ReleaseBlock(std::uint32_t addr,std::uint32_t size,std::uint32_t bucket){
      if(size!=12u||bucket!=12u)std::abort();
      freed.push_back(addr);
    }
  } ops;
  ops.words={{0x2090,0},{0x2040,0x2400},{0x2404,0x2400},{0x2200,0x2500},
      {0x2500,0x2600},{0x2504,0x2500},{0x2508,0},
      {0x2600,0x3000},{0x2604,0x40a00000},{0x2608,0x3f800000},
      {0x30a8,0x4000},{0x305c,0x40400000},{0x40b0,0x5001},{0x40b4,3},
      {0x5044,1},{0x5094,3},{0x50e4,5}};
  const auto initial=ops.words;
  ProcessOriginalAnimationEvents(0x2000u,0x2200u,1u,ops);
  check(ops.words==initial && ops.freed.empty());
  ops.words[0x2090]=1;
  ProcessOriginalAnimationEvents(0x2000u,0x2200u,257u,ops);
  check(ops.words.at(0x2040)==0xa000u && ops.words.at(0xa000)==0x5000u);
  check(ops.words.at(0xa004)==0xa010u && ops.words.at(0xa010)==0x50a0u);
  check(ops.words.at(0xa014)==0xa000u && ops.words.at(0xa008)==0xa010u);
  check(ops.words.at(0x305c)==0x3f800000u && ops.words.at(0x2200)==0u);
  check((ops.freed==std::vector<std::uint32_t>{0x2400u,0x2600u,0x2500u}));
  ops.words=initial;ops.words[0x2090]=1;ops.freed.clear();
  ProcessOriginalAnimationEvents(0x2000u,0x2200u,256u,ops);
  check(ops.words.at(0x2040)==0u && ops.words.at(0x2200)==0u && ops.words.at(0x305c)==0x3f800000u);
  check((ops.freed==std::vector<std::uint32_t>{0x2400u,0x2600u,0x2500u}));
  ops.words=initial;ops.words[0x2090]=1;ops.freed.clear();ops.fail=true;
  ProcessOriginalAnimationEvents(0x2000u,0x2200u,1u,ops);
  check(ops.words.at(0x2040)==0u && ops.words.at(0x2200)==0u && ops.words.at(0x305c)==0x3f800000u);
  check((ops.freed==std::vector<std::uint32_t>{0x2400u,0x2600u,0x2500u}));
}
