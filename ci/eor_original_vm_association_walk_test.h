#pragma once
#include "eor_original_vm_association_walk.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmAssociationWalk() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::map<U,U> m;
    std::vector<U> seen;
    U owner=0x2000u,observer=0x1000u,mode=0;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a);}
    void WriteWord(U a,U v){m.at(a)=v;}
    void WriteByte(U a,U v){Check(v<=255u);WriteWord(a,v);}
    void Dispatch(U p){
      seen.push_back(p);
      if(seen.size()!=1u)return;
      if(mode==1u)RepairOriginalAssociationObservers(owner,0x8040u,*this);
      else if(mode==2u)WriteWord(owner+4u,0u);
    }
    void CallAssociationVirtual(U method,U p,U o,U context){Check(method==p+8u && o==owner && context==7u);Dispatch(p);}
    void CallAssociationReset(U p){Dispatch(p);}
  };
  for(U mode=0;mode<3u;++mode)for(U key:{0u,7u}){
    Ops ops;ops.mode=mode;
    constexpr U table=0x3000u,prior=0x4000u;
    ops.m={{ops.owner+4u,table},{table,0x8000u},{table+4u,0x8000u},{table+16u,prior},
      {prior,0u},{prior+4u,1u},{prior+8u,prior},{prior+12u,0u}};
    for(U off:{0u,4u,8u,12u})ops.m[ops.observer+off]=0xdeadu;
    for(U i=0;i<4u;++i){const U n=0x8000u+64u*i,p=0x9000u+64u*i,v=0xa000u+64u*i;
      ops.m[n+0u]=0u;ops.m[n+4u]=0u;ops.m[n+16u]=i==3u?0u:n+64u;
      ops.m[n+20u]=i==3u?key+1u:key;ops.m[n+24u]=p;ops.m[p]=v;ops.m[v+40u]=p+8u;
    }
    WalkOriginalVmAssociations(ops.owner,key,ops.observer,ops);
    const std::vector<U> want=mode==0u?std::vector<U>{0x9000u,0x9040u,0x9080u}:mode==1u?std::vector<U>{0x9000u,0x9080u}:std::vector<U>{0x9000u};
    Ops::Check(ops.seen==want);
    if(mode!=2u)Ops::Check(ops.m.at(table+16u)==prior && ops.m.at(prior+8u)==prior && !ops.m.at(prior+12u));
    else Ops::Check(!ops.m.at(ops.owner+4u));
  }
}
