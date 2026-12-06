#pragma once
#include "eor_original_vm_arena_blocks.h"
#include "eor_original_vm_arena_search.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmArenaBlocks() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::array<unsigned char,1024> bytes{};
    U count=0;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadWord(U a){
      if(a==0x82ed31b8u)return count;
      Check(a>=0x1000u && a<=0x13fcu);
      U v=0;for(U i=0;i<4u;++i)v=(v<<8)|bytes[a-0x1000u+i];return v;
    }
    void WriteWord(U a,U v){
      if(a==0x82ed31b8u){count=v;return;}
      Check(a>=0x1000u && a<=0x13fcu);
      for(U i=0;i<4u;++i)bytes[a-0x1000u+i]=static_cast<unsigned char>(v>>((3u-i)*8u));
    }
    U CarveVmArenaBlock(U a,U p,U n,U node,U metadata){return CarveOriginalVmArenaBlock(a,p,n,node,metadata,*this);}
  };
  const auto check=Ops::Check;
  constexpr U arena=0x1000u;
  constexpr U free_bit=0x80000000u,mask=0x7fffffffu;
  for(U trial=0;trial<64u;++trial){
    Ops ops;
    const U start=0x1100u+4u*(trial%8u),size=512u,end=start+size;
    ops.WriteWord(arena,start);ops.WriteWord(arena+4u,start);ops.WriteWord(arena+8u,start);
    ops.WriteWord(arena+12u,end);ops.WriteWord(arena+16u,0xffffffffu);
    ops.WriteWord(start,0u);ops.WriteWord(start+4u,size|free_bit);ops.WriteWord(start+8u,0u);ops.WriteWord(start+12u,0u);
    std::map<U,U> live;U rng=0x500000u+trial,allocated_count=0u;
    const auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    const auto verify=[&](){
      std::vector<U> free;std::map<U,U> seen;
      U p=ops.ReadWord(arena+8u),previous=0u;
      check(p>=start && p<end);
      while(p<end){
        check(ops.ReadWord(p)==previous);
        const U word=ops.ReadWord(p+4u),length=word&mask;
        check(length>=16u && length%4u==0u && length<=end-p);
        if(word&free_bit){check(free.empty()||free.back()!=previous);free.push_back(p);}
        else{
          const U address=p+8u;const U request=live.at(address);
          check(request<=length-8u);check(seen.emplace(address,request).second);
          for(U j=0;j<request;++j)check(ops.bytes[address-0x1000u+j]==static_cast<unsigned char>(address+j));
        }
        previous=p;p+=length;
      }
      check(p==end && seen==live);
      check(ops.ReadWord(arena)==(free.empty()?0u:free.front()));
      check(ops.ReadWord(arena+4u)==(free.empty()?0u:free.back()));
      for(std::size_t i=0;i<free.size();++i){
        check(ops.ReadWord(free[i]+8u)==(i?free[i-1]:0u));
        check(ops.ReadWord(free[i]+12u)==(i+1u<free.size()?free[i+1u]:0u));
      }
      check(ops.count==allocated_count);
    };
    verify();
    for(U i=0;i<128u;++i){
      if(!live.empty() && random()%3u==0u){
        auto it=live.begin();for(U j=random()%static_cast<U>(live.size());j;--j)++it;
        check(ReleaseOriginalVmArenaBlock(arena,it->first,ops)!=0u);live.erase(it);
      }else{
        const U requested=random()%160u,alignment=4u<<(random()%5u);
        const U p=SearchOriginalVmArena(arena,requested,alignment,0u,0u,(random()&1u)!=0u,ops);
        if(p){
          check((p&(alignment-1u))==0u && live.emplace(p,requested).second);
          ++allocated_count;
          for(U j=0;j<requested;++j)ops.bytes[p-0x1000u+j]=static_cast<unsigned char>(p+j);
        }
      }
      verify();
    }
    while(!live.empty()){auto it=live.begin();check(ReleaseOriginalVmArenaBlock(arena,it->first,ops)!=0u);live.erase(it);verify();}
    check(ops.ReadWord(arena)==ops.ReadWord(arena+8u)&&ops.ReadWord(arena+4u)==ops.ReadWord(arena+8u));
    check(ReleaseOriginalVmArenaBlock(arena,0u,ops)==0u);verify();
  }
}
