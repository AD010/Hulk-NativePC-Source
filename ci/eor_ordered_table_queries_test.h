#pragma once
#include "eor_ordered_table_queries.h"
#include <cassert>

inline void TestOriginalOrderedTableQueries() {
  using namespace hulk::eor::ordered_table;
  struct Node { Node* previous; Node* next; unsigned key,value; };
  Node nodes[5]{};
  const unsigned keys[]{1,1,3,3,4},values[]{7,8,7,1,2};
  for(unsigned i=0;i<5;++i)nodes[i]={i?nodes+i-1:nodes+4,i<4?nodes+i+1:nullptr,keys[i],values[i]};
  assert(Count(nodes)==5 && KeyRuns(nodes)==3);
  assert(Count<Node>(nullptr)==0 && KeyRuns<Node>(nullptr)==0);
  assert(Equal(nodes,nodes) && Equal<Node>(nullptr,nullptr));
  assert(!Equal(nodes,nodes+1) && !Equal<Node>(nodes,nullptr));
  assert(FindValue(nodes,7u)==nodes && FindValue(nodes,9u)==nullptr);
  unsigned out=99;
  assert(PreviousEqual(nodes,nodes[0],&out)==nullptr && out==99);
  assert(NextEqual(nodes[0],&out)==nodes+1 && out==8);
  assert(PreviousEqual(nodes,nodes[1],&out)==nodes && out==7);
  assert(NextEqual(nodes[1],&out)==nullptr && out==7);
  assert(NextEqual(nodes[2],static_cast<unsigned*>(nullptr))==nodes+3);
  assert(NextEqual(nodes[4],&out)==nullptr && out==7);
}
