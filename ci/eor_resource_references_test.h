#pragma once
#include "eor_resource_references.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalResourceReferences() {
  using namespace hulk::eor::resource;
  const auto check=[](bool ok){if(!ok)std::abort();};
  using Event=std::array<std::uint32_t,4>;
  struct Ops {
    std::map<std::uint32_t,std::uint32_t> words;
    std::vector<Event> events;
    std::uint32_t node=0;
    std::uint32_t ReadWord(std::uint32_t a){return words.at(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v){words.at(a)=v;}
    void Lock(std::uint32_t a,std::uint32_t f){events.push_back({1,a,f,0});}
    void Unlock(std::uint32_t a){events.push_back({2,a,0,0});}
    std::uint32_t FindNode(std::uint32_t t,std::uint32_t key,std::uint32_t f){events.push_back({3,t,key,f});return node;}
    void EraseNode(std::uint32_t t,std::uint32_t n){events.push_back({4,t,n,0});}
    void EraseKey(std::uint32_t t,std::uint32_t key){events.push_back({5,t,key,0});}
    void CallVirtual(std::uint32_t r,std::uint32_t slot){events.push_back({6,r,slot,0});}
  } ops;
  constexpr std::uint32_t r=0x2000u,owner=0x3000u,n=0x4000u;
  ops.words={{r+8u,0},{r+12u,17},{r+16u,0xffffffffu},{n+24u,1}};
  RetainOriginalResource(r,ops);check(ops.words.at(r+16u)==0 && ops.events.empty());
  ops.words[r+16u]=1;
  ReleaseOriginalResource(r,ops);
  check(ops.words.at(r+16u)==0 && (ops.events==std::vector<Event>{{6,r,64,0},{6,r,60,0}}));
  ops.events.clear();ops.words[r+8u]=owner;ops.words[r+16u]=1;ops.node=n;
  ReleaseOriginalResource(r,ops);
  check(ops.words.at(r+16u)==1 && ops.words.at(n+24u)==1);
  check((ops.events==std::vector<Event>{{1,owner+4u,0xffffffffu,0},{3,owner+40u,17,0},{4,owner+40u,n,0},{2,owner+4u,0,0}}));
  ops.events.clear();ops.node=0;
  ReleaseOriginalResource(r,ops);
  check(ops.words.at(r+16u)==0);
  check((ops.events==std::vector<Event>{{1,owner+4u,0xffffffffu,0},{3,owner+40u,17,0},{2,owner+4u,0,0},
      {6,r,64,0},{1,owner+4u,0xffffffffu,0},{5,owner+32u,17,0},{2,owner+4u,0,0},{6,r,60,0}}));
  ops.events.clear();RetainOriginalResource(r,ops);
  check(ops.words.at(r+16u)==1 && (ops.events==std::vector<Event>{{1,owner+4u,0xffffffffu,0},{2,owner+4u,0,0}}));
}
