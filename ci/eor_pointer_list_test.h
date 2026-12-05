#pragma once
#include "eor_pointer_list.h"
#include <array>
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

inline void TestOriginalPointerList() {
  using List=hulk::eor::PointerList<int>;
  List list;
  std::array<int,32> objects{};
  std::vector<List::Node*> nodes;
  std::vector<int*> values;
  std::uint32_t rng=0x7755bb33u;
  auto next=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
  auto check=[&](){
    assert(list.Count()==nodes.size());
    assert(list.Head()==(nodes.empty()?nullptr:nodes.front()));
    assert(list.Tail()==(nodes.empty()?nullptr:nodes.back()));
    for(std::size_t i=0;i<nodes.size();++i){
      assert(nodes[i]->value==values[i]);
      assert(nodes[i]->previous==(i?nodes[i-1]:nodes.back()));
      assert(nodes[i]->next==(i+1<nodes.size()?nodes[i+1]:nullptr));
    }
    for(std::size_t i=0;i<=objects.size();++i){
      auto* value=i==objects.size()?nullptr:&objects[i];
      auto found=std::find(values.begin(),values.end(),value);
      assert(list.Find(value)==(found==values.end()?nullptr:nodes[found-values.begin()]));
    }
  };
  for(unsigned n=0;n<50000;++n){
    auto id=next()%33u;auto* value=id==32?nullptr:&objects[id];
    auto op=next()%7u;if(nodes.empty())op%=2u;
    if(nodes.size()>128u)op=4;
    if(op==0){auto* p=list.PushFront(value);assert(p);nodes.insert(nodes.begin(),p);values.insert(values.begin(),value);}
    else if(op==1){auto* p=list.PushBack(value);assert(p);nodes.push_back(p);values.push_back(value);}
    else if(op==2){auto i=next()%nodes.size();auto* p=list.InsertBefore(*nodes[i],value);assert(p);nodes.insert(nodes.begin()+i,p);values.insert(values.begin()+i,value);}
    else if(op==3){auto i=next()%nodes.size();auto* p=list.InsertAfter(*nodes[i],value);assert(p);nodes.insert(nodes.begin()+i+1,p);values.insert(values.begin()+i+1,value);}
    else if(op==4){auto i=next()%nodes.size();list.Erase(*nodes[i]);nodes.erase(nodes.begin()+i);values.erase(values.begin()+i);}
    else if(op==5){list.Clear();nodes.clear();values.clear();}
    else {
      std::size_t i=values.size();
      list.ClearAndRelease([&](int* released) noexcept {assert(i && released==values[--i]);});
      assert(i==0);nodes.clear();values.clear();
    }
    check();
  }
}
