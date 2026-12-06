#pragma once
#include "eor_original_vm_managed_heap.h"
#include <array>
#include <cstdlib>
#include <map>
#include <set>
#include <vector>

inline void TestOriginalVmManagedHeap() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::array<unsigned char,0x4000> mem{};
    U count=0,locks=0,pool_calls=0,raw=0,raw_released=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){
      if(a==0x82ed2ac0u)return 1u;
      Check(a>=0x1000u&&a<0x5000u);return mem[a-0x1000u];
    }
    U ReadWord(U a){if(a==0x82ed31b8u)return count;U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    void WriteByte(U a,U v){Check(a>=0x1000u&&a<0x5000u);mem[a-0x1000u]=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){if(a==0x82ed31b8u){count=v;return;}WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void LockVmHeap(U a,U t){Check(a==0x102cu&&t==0xffffffffu&&locks==0u);++locks;}
    void UnlockVmHeap(U a){Check(a==0x102cu&&locks==1u);--locks;}
    U AllocateVmRaw(U,U,U,U){return raw;}
    void ReleaseVmRawAllocation(U a){Check(a==raw&&raw!=0u);++raw_released;}
    // Model the original separate pool boundary, not physical pool storage.
    void ReleaseVmDescriptorPool(U a,U n,U b){Check(a>=0x3000u&&a<0x31e0u&&n==12u&&b==12u&&locks==0u);++pool_calls;}
    U AllocateVmStringHeap(U f,U s,U n){return OriginalVmManagedHeap<Ops>(*this).Allocate(0x1000u,f,s,n,4u,0u,0u,0x2000u);}
    void ReleaseVmStringHeap(U a){OriginalVmManagedHeap<Ops>(*this).Release(0x1000u,a);}
    U AllocateVmStringPool(U,U){std::abort();}
    void ReleaseVmStringPool(U,U,U){std::abort();}
    void CopyVmStringBytes(U d,U s,U n){for(U i=0;i<n;++i)WriteByte(d+i,ReadByte(s+i));}
  };
  const auto check=Ops::Check;
  constexpr U manager=0x1000u,arena=manager+4u,scratch=0x2000u,first=0x3000u,nd=40u,mask=0x7fffffffu,free_bit=0x80000000u;
  for(U trial=0;trial<32u;++trial){
    Ops ops;OriginalVmManagedHeap<Ops> heap(ops);
    const U start=0x4000u+4u*(trial%8u),end=start+512u;
    ops.WriteByte(manager,1u);ops.WriteWord(arena,start);ops.WriteWord(arena+4u,start);ops.WriteWord(arena+8u,start);ops.WriteWord(arena+12u,end);ops.WriteWord(arena+16u,0xffffffffu);
    ops.WriteWord(start,0u);ops.WriteWord(start+4u,512u|free_bit);ops.WriteWord(start+8u,0u);ops.WriteWord(start+12u,0u);
    ops.WriteWord(manager+196u,first);for(U i=0;i<nd;++i)ops.WriteWord(first+12u*i,i+1u<nd?first+12u*(i+1u):0u);
    std::map<U,U> live;U rng=0x510000u+trial,successful=0;
    const auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    const auto verify=[&](){
      std::set<U> available,addresses;std::vector<U> free;
      for(U d=ops.ReadWord(manager+196u);d;d=ops.ReadWord(d))check(d>=first&&d<first+12u*nd&&(d-first)%12u==0u&&!live.count(d)&&available.insert(d).second);
      check(available.size()+live.size()==nd&&ops.ReadWord(manager+228u)==live.size()&&ops.locks==0u&&ops.count==successful);
      for(const auto& [d,n]:live){const U p=ops.ReadWord(d);check(addresses.insert(p).second);for(U j=0;j<n;++j)check(ops.ReadByte(p+j)==((p+j)&255u));}
      U p=ops.ReadWord(arena+8u),prev=0;check(p>=start&&p<end);
      while(p<end){
        check(ops.ReadWord(p)==prev);const U size=ops.ReadWord(p+4u),n=size&mask;check(n>=16u&&n%4u==0u&&n<=end-p);
        if(size&free_bit){check(free.empty()||free.back()!=prev);free.push_back(p);}else check(addresses.erase(p+8u)==1u);
        prev=p;p+=n;
      }
      check(p==end&&addresses.empty());check(ops.ReadWord(arena)==(free.empty()?0u:free.front())&&ops.ReadWord(arena+4u)==(free.empty()?0u:free.back()));
      for(std::size_t i=0;i<free.size();++i)check(ops.ReadWord(free[i]+8u)==(i?free[i-1]:0u)&&ops.ReadWord(free[i]+12u)==(i+1u<free.size()?free[i+1u]:0u));
    };
    for(U i=0;i<128u;++i){
      if(!live.empty()&&random()%3u==0u){auto it=live.begin();for(U j=random()%static_cast<U>(live.size());j;--j)++it;heap.Release(manager,it->first);live.erase(it);}
      else{const U n=random()%180u,al=4u<<(random()%5u),f=random(),s=random();const U d=heap.Allocate(manager,f,s,n,al,0u,0u,scratch);
        if(d){const U p=ops.ReadWord(d);check((p&(al-1u))==0u&&ops.ReadWord(d+4u)==s&&ops.ReadWord(d+8u)==((al<<16)|(f&65535u))&&live.emplace(d,n).second);++successful;for(U j=0;j<n;++j)ops.WriteByte(p+j,p+j);}
      }verify();
    }
    while(!live.empty()){auto it=live.begin();heap.Release(manager,it->first);live.erase(it);verify();}
    // Long strings take the descriptor path, not a mocked heap pointer.
    constexpr U slot=0x2100u,text=0x2200u;
    ops.WriteWord(slot,kOriginalEmptyString);for(U i=0;i<160u;++i)ops.WriteByte(text+i,1u+i);
    AssignOriginalVmStringStorage(slot,text,160u,ops);++successful;
    const U d=ops.ReadWord(slot),p=ResolveOriginalVmString(d,ops);check(d>=first&&d<first+12u*nd&&(d-first)%12u==0u);check(ops.ReadWord(manager+228u)==1u&&p==ops.ReadWord(d));
    for(U i=0;i<160u;++i)check(ops.ReadByte(p+i)==1u+i);
    check(ops.ReadByte(p+160u)==0u);ClearOriginalVmStringStorage(slot,ops);check(ops.ReadWord(slot)==kOriginalEmptyString);verify();
    ops.raw=0x9000u;check(heap.Allocate(manager,0u,0u,4096u,4u,0u,0u,scratch)==0x9001u);heap.Release(manager,0x9001u);check(ops.raw_released==1u);heap.Release(manager,0u);verify();
  }
}
