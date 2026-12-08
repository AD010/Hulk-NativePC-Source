#pragma once
#include "eor_original_filesystem_registry.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <vector>

inline void TestOriginalFileSystemNameStorage(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){auto& w=m.at(a&~3u);const auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    U Alloc(U n){const auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0xababababu;return p;}
    void Free(U p,U n){Check(live.at(p)==n);live.erase(p);}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==28u||n==32u));return Alloc(n);}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&(n==28u||n==32u));Free(p,n);}
    U CallOriginalFileSystemAllocateRecord(U n){Check(n==8u);return Alloc(n);}
    U CallOriginalFileSystemBufferConstruct(U p,U n){Check(live.at(p)==28u&&n==65536u);return p;}
    U CallOriginalArchivePathAllocate(U n){Check(n>1u&&n<=64u);return Alloc(n);}
    void CallOriginalArchivePathFree(U p){Free(p,live.at(p));}
    void Put(U p,const std::string& s){for(U i=0;i<=s.size();i+=4u)m[p+i]=0u;for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));}
    std::string Get(U p){std::string s;for(U i=0;i<64u;++i){const auto c=ReadByte(p+i);if(!c)return s;s.push_back(static_cast<char>(c));}std::abort();}
    U ValidateBranch(U node,U parent){if(!node)return 1u;Check(live.at(node)==32u&&ReadWord(node+8u)==0xababababu&&(ReadWord(node+12u)&~3u)==parent);const auto tag=ReadWord(node+12u)&3u;Check(tag<=1u);if(tag==1u){for(U side=0;side<2u;++side)if(auto child=ReadWord(node+4u*side))Check(!(ReadWord(child+12u)&3u));}const auto a=ValidateBranch(ReadWord(node),node),b=ValidateBranch(ReadWord(node+4u),node);Check(a==b);return a+U(!tag);}
    void Validate(U t,const std::multimap<std::string,U>& expected){const auto head=ReadWord(t),root=ReadWord(t+4u);Check(bool(head)==bool(root));if(root){Check(!ReadWord(root+12u));(void)ValidateBranch(root,0u);}auto it=expected.begin();U previous=0;for(auto n=head;n;n=ReadWord(n+20u)){Check(it!=expected.end()&&live.at(n)==32u&&ReadWord(n+8u)==0xababababu&&Get(ReadWord(n+28u))==it->first&&ReadWord(n+24u)==it->second);if(previous)Check(ReadWord(n+16u)==previous);previous=n;++it;}Check(it==expected.end());if(head)Check(ReadWord(head+16u)==previous);}
    void Drop(U t,U depth){OriginalOwnerRegistryStorage<Ops> ints(*this);OriginalFileSystemNameStorage<Ops> names(*this);for(auto n=ReadWord(t);n;){const auto next_node=ReadWord(n+16u),record=ReadWord(n+24u),child=ReadWord(record+4u);if(child){if(depth==3u)names.ClearRegistryTable(child);else Drop(child,depth+1u);Free(child,8u);}Free(record,8u);n=next_node;}ints.ClearRegistryTable(t);}
  };
  constexpr U table=0x20000u,fs=0x21000u,base=0x30000u;
  const std::vector<std::string> keys={"","A","AA","AAB","AB","ARC","arc","B","Z","ZAA","\x80","\xff","LONG_EXTENSION"};
  for(U mode=0;mode<64u;++mode){
    Ops o;o.m={{table,0u},{table+4u,0u},{fs+4u,0u},{fs+8u,0u},{fs+52u,0u},{OriginalArchiveEmptyPath,0u}};
    for(U i=0;i<keys.size();++i)o.Put(base+256u*i,keys[i]);
    OriginalFileSystemNameStorage<Ops> names(o);std::multimap<std::string,U> expected;std::vector<U> live;std::mt19937 rng(mode+166u);
    for(U i=0;i<96u;++i){
      if(!live.empty()&&rng()%3u==0u){const auto index=rng()%live.size();const auto node=live[index];live.erase(live.begin()+static_cast<std::ptrdiff_t>(index));auto range=expected.equal_range(o.Get(o.ReadWord(node+28u)));for(auto it=range.first;it!=range.second;++it)if(it->second==o.ReadWord(node+24u)){expected.erase(it);break;}names.EraseRegistryEntry(table,node);}
      else{const auto index=rng()%keys.size();const U allow=rng()%2u;const U hint=FindOriginalFileSystemNameNode(table,base+256u*static_cast<U>(index),0u,o);const U n=names.InsertRegistryEntry(table,base+256u*static_cast<U>(index),i+1u,allow);Ops::Check(bool(n)==(!hint||allow));if(n){live.push_back(n);auto at=expected.lower_bound(keys[index]);if(hint)++at;expected.emplace_hint(at,keys[index],i+1u);}}
      o.Validate(table,expected);
    }
    names.ClearRegistryTable(table);Ops::Check(o.live.empty()&&!o.ReadWord(table)&&!o.ReadWord(table+4u));
    Ops::Check(InitializeOriginalFileSystemWithNames(fs,0u,0xffffffffu,o));const auto buffer=o.ReadWord(fs+56u);
    for(U i=0;i<keys.size();++i){const U index=(i+mode)%static_cast<U>(keys.size());Ops::Check(RegisterOriginalFileSystemFactoryWithNames(fs,0u,1u,0u,1u,base+256u*index,0x1000u+index,o));}
    for(U i=0;i<keys.size();++i)Ops::Check(FindOriginalFileSystemFactory(fs,0u,1u,0u,1u,base+256u*i,o)==0x1000u+i);
    for(U i=0;i<keys.size();++i){Ops::Check(RegisterOriginalFileSystemFactoryWithNames(fs,0u,1u,0u,1u,base+256u*i,0x2000u+i,o));Ops::Check(FindOriginalFileSystemFactory(fs,0u,1u,0u,1u,base+256u*i,o)==0x2000u+i);}
    o.Drop(fs+4u,0u);o.ReleaseVmValue(buffer,28u,28u);Ops::Check(o.live.empty());
  }
}
