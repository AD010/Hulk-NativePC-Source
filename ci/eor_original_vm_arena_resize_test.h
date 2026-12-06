#pragma once
#include "eor_original_vm_arena_resize.h"
#include "eor_original_vm_arena_search.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>
#include <utility>

inline void TestOriginalVmArenaResize() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::array<unsigned char,1024> bytes{};
    U count=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){if(a==0x82ed31b8u)return count;Check(a>=0x1000u&&a<=0x13fcu);U v=0;for(U i=0;i<4u;++i)v=(v<<8)|bytes[a-0x1000u+i];return v;}
    void WriteWord(U a,U v){if(a==0x82ed31b8u){count=v;return;}Check(a>=0x1000u&&a<=0x13fcu);for(U i=0;i<4u;++i)bytes[a-0x1000u+i]=static_cast<unsigned char>(v>>((3u-i)*8u));}
    void MoveVmArenaBytes(U d,U s,U n){Check(d>=0x1000u&&d<=0x1400u&&s>=0x1000u&&s<=0x1400u&&n<=0x1400u-d&&n<=0x1400u-s);std::vector<unsigned char> copy;for(U i=0;i<n;++i)copy.push_back(bytes[s-0x1000u+i]);for(U i=0;i<n;++i)bytes[d-0x1000u+i]=copy[i];}
    U CarveVmArenaBlock(U a,U p,U n,U node,U m){return CarveOriginalVmArenaBlock(a,p,n,node,m,*this);}
  };
  const auto check=Ops::Check;
  constexpr U arena=0x1000u,mask=0x7fffffffu;
  U growths=0,relocations=0;
  for(U trial=0;trial<64u;++trial){
    Ops ops;const U base=0x1100u+trial%16u;
    InitializeOriginalVmArena(arena,base,8u,ops);
    check(!OriginalVmFreeTailEnd(arena,ops)&&ops.ReadWord(arena+16u)==1u);
    InitializeOriginalVmArena(arena,base,512u,ops);
    const U end=ops.ReadWord(arena+12u);
    std::map<U,std::vector<unsigned char>> live;U rng=0x520100u+trial;
    const auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    const auto verify=[&](){
      std::vector<U> free;U p=ops.ReadWord(arena+8u),prev=0,allocated=0;
      check(p>=base&&p<end);
      while(p<end){
        check(ops.ReadWord(p)==prev);const U word=ops.ReadWord(p+4u),n=word&mask;
        check(n>=16u&&n%4u==0u&&n<=end-p);
        if(word>>31){check(free.empty()||free.back()!=prev);free.push_back(p);}else{
          ++allocated;const auto& data=live.at(p+8u);check(data.size()<=n-8u);
          for(std::size_t j=0;j<data.size();++j)check(ops.bytes[p+8u-0x1000u+j]==data[j]);
          check(OriginalVmPayloadSize(p+8u,ops)==n-8u);
          check(OriginalVmPreviousBlockFree(p+8u,ops)==(prev!=0u&&!free.empty()&&free.back()==prev));
        }
        prev=p;p+=n;
      }
      check(p==end&&allocated==live.size());
      check(ops.ReadWord(arena)==(free.empty()?0u:free.front())&&ops.ReadWord(arena+4u)==(free.empty()?0u:free.back()));
      check(OriginalVmFreeTailEnd(arena,ops)==(free.empty()?0u:free.back()+(ops.ReadWord(free.back()+4u)&mask)));
      for(std::size_t i=0;i<free.size();++i)check(ops.ReadWord(free[i]+8u)==(i?free[i-1]:0u)&&ops.ReadWord(free[i]+12u)==(i+1u<free.size()?free[i+1u]:0u));
    };
    for(U i=0;i<128u;++i){
      const U action=random()%6u;
      if(!live.empty()&&action<3u){
        auto it=live.begin();for(U j=random()%static_cast<U>(live.size());j;--j)++it;
        const U p=it->first;
        if(action==0u){ReleaseOriginalVmArenaBlock(arena,p,ops);live.erase(it);}
        else if(action==1u){
          const U n=4u*(random()%17u);const U dest=ExtendOriginalVmArenaBlockBackward(arena,p,n,ops);
          if(dest){check(dest==p-n);auto data=it->second;live.erase(it);data.insert(data.begin(),ops.bytes.begin()+dest-0x1000u,ops.bytes.begin()+p-0x1000u);check(live.emplace(dest,std::move(data)).second);if(n)++growths;}
        }else{
          const U al=4u<<(random()%5u);const bool can=CanRealignOriginalVmArenaBlock(p,al,ops);const U dest=RealignOriginalVmArenaBlock(arena,p,al,ops);
          check(can==(dest!=p));if(dest!=p){check((dest&(al-1u))==0u);auto data=it->second;live.erase(it);check(live.emplace(dest,std::move(data)).second);++relocations;}
        }
      }else{
        const U n=8u+random()%100u,al=4u<<(random()%5u);const U p=SearchOriginalVmArena(arena,n,al,0u,0u,(random()&1u)!=0u,ops);
        if(p){std::vector<unsigned char> data;for(U j=0;j<n;++j){const auto v=static_cast<unsigned char>(random());ops.bytes[p-0x1000u+j]=v;data.push_back(v);}check(live.emplace(p,std::move(data)).second);}
      }
      verify();
    }
    while(!live.empty()){auto it=live.begin();ReleaseOriginalVmArenaBlock(arena,it->first,ops);live.erase(it);verify();}
    check(OriginalVmFreeTailEnd(arena,ops)==end&&OriginalVmPayloadSize(0u,ops)==0u);
  }
  check(growths>0u&&relocations>0u);
}
