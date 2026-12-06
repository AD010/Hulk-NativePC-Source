#pragma once
#include "eor_original_vm_instance_archive.h"
#include <map>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdlib>

inline void TestOriginalVmInstanceArchive(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> alloc,released,wire;std::size_t i=0,j=0;
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U AllocateVmValue(U n,U b){if(n!=b)std::abort();return alloc.at(i++);}
    void ReleaseVmValue(U p,U n,U b){if(n!=b)std::abort();released.push_back(p);}
    void CallVmArchiveWrite(U f,U a,U p,U n){if(f!=0x22222222u||a!=0x5000u||n!=4u)std::abort();wire.push_back(ReadWord(p));}
    void CallVmArchiveRead(U f,U a,U p,U n){if(f!=0x11111111u||a!=0x5000u||n!=4u)std::abort();WriteWord(p,wire.at(j++));}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U src=0x1000u,dst=0x1100u,archive=0x5000u,scratch=0x7000u;
  ops.m={{0x82ed2de4u,0u},{src+16u,0x12345678u},{dst+16u,0xdeadbeefu},{archive,0x5100u},{0x5108u,0x11111111u},{0x510cu,0x22222222u}};
  InitializeOriginalVmInstanceReference(src,ops);InitializeOriginalVmInstanceReference(dst,ops);
  ops.alloc={0x2000u,0x2010u,0x2020u,0x3000u};
  for(U id:{42u,0u,17u})check(AppendOriginalVmInstanceNode(src+20u,id,ops));
  check(AppendOriginalVmInstanceNode(dst+20u,99u,ops));
  WriteOriginalVmInstanceArchive(src,archive,scratch,ops);
  check((ops.wire==std::vector<U>{0x12345678u,3u,17u,0u,42u}));
  ops.WriteWord(dst+8u,0x8100u);ops.WriteWord(dst+12u,0x8200u);
  ops.alloc={0x3100u,0u,0x3120u};ops.i=0;
  ReadOriginalVmInstanceArchive(dst,archive,scratch,ops);
  check(ops.j==ops.wire.size()&&ops.ReadWord(dst+16u)==0x12345678u&&ops.ReadWord(dst+8u)==0x8100u&&ops.ReadWord(dst+12u)==0x8200u);
  check((ops.released==std::vector<U>{0x3000u})&&CountOriginalVmInstanceNodes(dst+20u,ops)==2u);
  ops.wire.clear();WriteOriginalVmInstanceChain(archive,dst+20u,scratch,ops);check((ops.wire==std::vector<U>{2u,17u,42u}));
  const std::array<U,5> words{0x12345678u,3u,17u,0u,42u};
  const auto before=ops.m;check(!CreateGuardedVmInstanceFromArchiveWords(std::span<const U>{words}.first(4u),ops)&&ops.m==before);
  ops.alloc={0x1200u,0x4000u,0u};ops.i=0;ops.released.clear();
  check(!CreateGuardedVmInstanceFromArchiveWords(words,ops)&&ops.ReadWord(0x82ed2de4u)==2u);
  check((ops.released==std::vector<U>{0x4000u,0x1200u}));
  ops.alloc={0x1200u,0x4000u,0x4010u,0x4020u};ops.i=0;
  check(CreateGuardedVmInstanceFromArchiveWords(words,ops)==0x1200u);
  ops.wire.clear();WriteOriginalVmInstanceArchive(0x1200u,archive,scratch,ops);check(std::equal(words.begin(),words.end(),ops.wire.begin(),ops.wire.end()));
  DeleteOriginalVmInstanceReference(0x1200u,1u,ops,[](auto,auto,auto){std::abort();});
  check(ops.ReadWord(0x82ed2de4u)==2u);
}
