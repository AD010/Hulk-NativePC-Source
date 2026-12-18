#pragma once
#include "eor_ordered_table_insert.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstddef>

inline void TestOriginalOrderedTableInitialize() {
  using namespace hulk::eor::ordered_table;
  InsertTable table;
  InsertNode list_anchor{}, tree_anchor{};
  table.head=&list_anchor;
  table.root=&tree_anchor;
  table.Initialize();
  assert(table.head==nullptr);
  assert(table.root==nullptr);
}

inline void TestOriginalOrderedTableInsert() {
  using namespace hulk::eor::ordered_table;
  TestOriginalOrderedTableInitialize();
  // The oracle checks list ordering, duplicate placement and tree invariants
  // after each transition. Full original-instruction differential is private.
  for(unsigned trial=0;trial<80;++trial){
    std::array<InsertNode,128> nodes{};
    std::array<bool,128> live{};
    InsertTable table;
    uint32_t rng=0x12e0a13du+trial;
    const auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    const auto verify=[&](){
      if(!table.root){assert(!table.head);for(bool active:live)assert(!active);return;}
      assert(table.root->tag==0 && !table.root->parent);
      std::array<bool,128> listed{},in_tree{};
      const auto tree_check=[&](auto&& self,InsertNode* p,InsertNode* parent,uint64_t lo,uint64_t hi)->unsigned {
        if(!p)return 1;
        const auto i=static_cast<std::size_t>(p-nodes.data());
        assert(i<nodes.size() && live[i] && !in_tree[i]);in_tree[i]=true;
        assert(p->parent==parent && p->tag<=1 && p->key>=lo && p->key<hi);
        if(p->tag==1)assert(!parent || parent->tag==0);
        const auto a=self(self,p->child[0],p,lo,p->key);
        const auto b=self(self,p->child[1],p,uint64_t(p->key)+1,hi);
        assert(a==b);return a+(p->tag==0);
      };
      (void)tree_check(tree_check,table.root,nullptr,0,uint64_t{1}<<32);
      auto* previous=static_cast<InsertNode*>(nullptr);
      for(auto* p=table.head;p;p=p->next){
        const auto i=static_cast<std::size_t>(p-nodes.data());
        assert(i<nodes.size() && live[i] && !listed[i]);listed[i]=true;
        assert(p->tag==2?(!in_tree[i] && !p->parent && !p->child[0] && !p->child[1]):in_tree[i]);
        if(previous){assert(p->previous==previous && p->key>=previous->key);
          assert((p->tag==2)==(p->key==previous->key));}
        else assert(p->tag!=2);
        previous=p;
      }
      assert(table.head && table.head->previous==previous && listed==live);
    };
    for(unsigned i=0;i<nodes.size();++i){
      const uint32_t key=trial%4==0?i:trial%4==1?127-i:trial%4==2?random()%8:random();
      auto* hint=table.SearchHint(key);
      table.Insert(nodes[i],key,i);live[i]=true;
      if(hint && hint->key==key)assert(hint->next==&nodes[i] && nodes[i].tag==2);
      verify();
      if(i>0 && i%3==0){
        const auto j=random()%(i+1);
        if(live[j]){table.Erase(nodes[j]);live[j]=false;verify();}
      }
    }
    if(trial%2==0){
      for(unsigned j=0;j<nodes.size();++j){
        if(live[j]){table.Erase(nodes[j]);live[j]=false;verify();}
      }
    }else{
      std::array<InsertNode*,128> order{};
      std::size_t count=0;
      for(auto* p=table.head;p;p=p->next)order[count++]=p;
      table.ClearNodes([&](InsertNode& n) noexcept {
        assert(count && order[--count]==&n);
        const auto j=static_cast<std::size_t>(&n-nodes.data());
        assert(live[j]);live[j]=false;
      });
      assert(count==0);verify();
      table.ClearNodes([](InsertNode&) noexcept {assert(false);});
    }
  }
}
