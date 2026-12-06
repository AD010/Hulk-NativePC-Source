#pragma once
#include "eor_original_vm_association_mutation.h"
#include "eor_ordered_table_insert.h"
#include "eor_original_vm_association_tree_lifecycle.h"
#include <array>
#include <cstdlib>
#include <map>
#include <set>
#include <tuple>

// Integration regression, not a guest ABI or allocator implementation.
// The address view exposes original fields of the existing native tree core.
inline void TestOriginalVmAssociationTrees() {
  using namespace hulk::eor::source_fields;
  using namespace hulk::eor::ordered_table;
  using U=std::uint32_t;
  struct Ops {
    struct Node : InsertNode { U address=0; };
    struct Table { InsertTable trees[2]; U observers=0; };
    std::map<U,U> words;
    std::map<U,Node> nodes;
    std::map<U,Table> tables;
    U next_node=0x100000u,next_table=0x10000u;
    static void Check(bool ok) { if(!ok)std::abort(); }
    static U Address(const InsertNode* p) {return p?static_cast<const Node*>(p)->address:0u;}
    InsertTable& Tree(U a) {Check((a&31u)==0u || (a&31u)==8u);return tables.at(a&~31u).trees[(a&31u)/8u];}
    U ReadWord(U a) {
      if(a>=0x100000u) {
        const auto& n=nodes.at(a&~31u);
        switch(a&31u) {
          case 0:return Address(n.child[0]);case 4:return Address(n.child[1]);
          case 8:return Address(n.parent)|n.tag;case 12:return Address(n.previous);
          case 16:return Address(n.next);case 20:return n.key;case 24:return n.value;
          default:std::abort();
        }
      }
      if(a>=0x10000u) {
        auto& t=tables.at(a&~31u);const U off=a&31u;
        if(off==16u)return t.observers;
        Check(off==0u || off==4u || off==8u || off==12u);
        return Address(off%8u==0u?t.trees[off/8u].head:t.trees[off/8u].root);
      }
      return words.at(a);
    }
    U ReadByte(U a) {return ReadWord(a);}
    void WriteWord(U a,U v) {
      if(a>=0x10000u) {
        Check(a<0x100000u);auto& t=tables.at(a&~31u);const U off=a&31u;
        if(off==16u){t.observers=v;return;}
        Check(v==0u && (off==0u || off==4u || off==8u || off==12u));
        if(off%8u==0u)t.trees[off/8u].head=nullptr;
        else t.trees[off/8u].root=nullptr;
        return;
      }
      words.at(a)=v;
    }
    U AllocateAssociationTable(U a,U b) {
      Check(a==20u && b==20u && next_table<0x100000u);
      const U p=next_table;next_table+=32u;Check(tables.try_emplace(p).second);return p;
    }
    U InsertAssociationTree(U a,U k,U v,U flag) {
      return InsertOriginalAssociationTree(a,k,v,flag,*this);
    }
    U InsertAssociationNode(U a,U hint,U k,U v) {
      Check(Address(Tree(a).SearchHint(k))==hint);
      const U p=next_node;next_node+=32u;
      auto [i,ok]=nodes.try_emplace(p);Check(ok);i->second.address=p;
      Tree(a).Insert(i->second,k,v);return p;
    }
    void EraseAssociationTree(U a,U p) {Tree(a).Erase(nodes.at(p));Check(nodes.erase(p)==1u);}
    void DestroyAssociationTable(U a,U flag) {
      const auto& t=tables.at(a);Check(flag==1u && !t.observers);
      for(const auto& tree:t.trees)Check(!tree.head && !tree.root);
      Check(DestroyOriginalAssociationTable(a,flag,*this)==a);
    }
    void ReleaseAssociationStorage(U p,U a,U b) {
      Check(a==b);
      if(a==28u)Check(nodes.erase(p)==1u);
      else {Check(a==20u);Check(tables.erase(p)==1u);}
    }
  } ops;
  const auto check=Ops::Check;
  constexpr U scratch=0x1000u,first=0x2000u,step=32u,count=12u;
  for(U i=0;i<32u;i+=4u)ops.words[scratch+i]=0u;
  for(U i=0;i<count;++i)ops.words[first+i*step+4u]=0u;
  using Triple=std::tuple<U,U,U>;
  std::map<Triple,U> expected;
  const auto add=[&](U o,U t,U k){AddOriginalVmAssociation(o,t,k,scratch,ops);++expected[{o,t,k}];};
  const auto remove=[&](U o,U t,U k){
    RemoveOriginalVmAssociation(o,t,k,scratch,ops);
    auto i=expected.find({o,t,k});if(i!=expected.end() && !--i->second)expected.erase(i);
  };
  const auto verify=[&](){
    auto want=expected;for(const auto& [triple,n]:expected){
      const auto [o,t,k]=triple;check(n!=0u);if(t>1u)want[{k,1u,o}]=1u;
    }
    std::map<Triple,U> actual;std::set<U> all_nodes;std::set<U> all_tables;
    for(U i=0;i<count;++i){
      const U o=first+i*step,table=ops.ReadWord(o+4u);if(!table)continue;
      check(all_tables.insert(table).second);
      const auto& pair=ops.tables.at(table).trees;
      std::set<U> primary,secondary;
      for(U j=0;j<2u;++j){
        const auto& tree=pair[j];check(tree.head && tree.root && !tree.root->parent && tree.root->tag==0u);
        std::set<U> reps,listed;
        const auto walk=[&](auto&& self,const InsertNode* n,const InsertNode* parent,std::uint64_t lo,std::uint64_t hi)->U{
          if(!n)return 1u;
          check(reps.insert(Ops::Address(n)).second && n->parent==parent && n->tag<=1u && n->key>=lo && n->key<hi);
          check(n->tag==0u || !parent || parent->tag==0u);
          const U l=self(self,n->child[0],n,lo,n->key),r=self(self,n->child[1],n,std::uint64_t(n->key)+1u,hi);
          check(l==r);return l+(n->tag==0u);
        };
        (void)walk(walk,tree.root,nullptr,0u,std::uint64_t{1}<<32u);
        const InsertNode* prev=nullptr;
        for(auto* n=tree.head;n;n=n->next){
          const U a=Ops::Address(n);check(listed.insert(a).second && all_nodes.insert(a).second);
          check(n->tag==2u?!reps.contains(a) && !n->parent && !n->child[0] && !n->child[1]:reps.contains(a));
          if(prev)check(n->previous==prev && n->key>=prev->key && (n->tag==2u)==(n->key==prev->key));else check(n->tag!=2u);
          if(j==0u){primary.insert(a);++actual[{o,n->key,n->value}];}
          else {check(secondary.insert(n->value).second && ops.nodes.at(n->value).value==n->key);}
          prev=n;
        }
        check(tree.head->previous==prev);
        for(U a:reps)check(listed.contains(a));
      }
      check(primary==secondary);
    }
    check(actual==want && all_nodes.size()==ops.nodes.size() && all_tables.size()==ops.tables.size());
  };
  // The original wrapper tests only the low byte, and the destructor
  // clears both trees even when its deallocation bit is not set.
  const U isolated=ops.AllocateAssociationTable(20u,20u);
  check(ops.InsertAssociationTree(isolated,0xffffffffu,1u,0u)!=0u);
  check(ops.InsertAssociationTree(isolated,0xffffffffu,2u,0x100u)==0u);
  check(ops.InsertAssociationTree(isolated,0xffffffffu,3u,0x101u)!=0u);
  check(ops.InsertAssociationTree(isolated+8u,0u,4u,0u)!=0u);
  ops.WriteWord(isolated+16u,0x1234u);
  check(DestroyOriginalAssociationTable(isolated,2u,ops)==isolated);
  check(ops.nodes.empty() && !ops.ReadWord(isolated) && !ops.ReadWord(isolated+4u));
  check(!ops.ReadWord(isolated+8u) && !ops.ReadWord(isolated+12u) && ops.ReadWord(isolated+16u)==0x1234u);
  check(DestroyOriginalAssociationTable(isolated,1u,ops)==isolated && ops.tables.empty());
  // Explicit duplicate/promotion and observer repair on a live nonempty table.
  add(first,2u,first+step);add(first,2u,first+step);add(first,3u,first+step);verify();
  const U table=ops.ReadWord(first+4u);
  check(FindOriginalAssociationOfType(first,2u,first+step,scratch+4u,0u,scratch,ops)!=0u);
  const U record=ops.ReadWord(scratch+4u),next=ops.ReadWord(record+16u);
  const U same=NextOriginalAssociationEntry(record,0u,ops);
  constexpr U unrestricted=0x3000u,restricted=0x3020u;
  for(U p:{unrestricted,restricted})for(U off:{0u,4u,8u,12u})ops.words[p+off]=0u;
  ops.words[unrestricted]=ops.words[restricted]=record;ops.words[restricted+4u]=1u;
  AppendOriginalAssociationObserver(table+16u,unrestricted,ops);
  AppendOriginalAssociationObserver(table+16u,restricted,ops);
  remove(first,2u,first+step);check(ops.words.at(unrestricted)==next && ops.words.at(restricted)==same);verify();
  EraseOriginalAssociationObserver(table+16u,unrestricted,ops);
  EraseOriginalAssociationObserver(table+16u,restricted,ops);
  U rng=0x8a63c17du;
  const auto random=[&](){rng^=rng<<13; rng^=rng>>17; rng^=rng<<5;return rng;};
  for(U i=0;i<2048u;++i){
    const U a=random()%count,b=(a+1u+random()%(count-1u))%count;
    const U o=first+a*step,k=first+b*step,t=random()%8u;
    const U type=t==1u?0u:t;
    if((random()&1u)!=0u)add(o,type,k);else remove(o,type,k);
    verify();
  }
  while(!expected.empty()){
    const auto [o,t,k]=expected.begin()->first;remove(o,t,k);verify();
  }
  check(ops.nodes.empty() && ops.tables.empty());
}
