#pragma once

namespace hulk::eor::ordered_table {
// Original 28-byte nodes contain tree links at +0/+4, tagged parent
// at +8, ordered-chain links at +12/+16, key at +20, payload at +24.
// This typed native view reproduces query semantics, not the guest ABI.
// Node storage and acyclic, key-ordered links are caller-owned.
template<class Node>
constexpr unsigned Count(const Node* head) noexcept {
  unsigned count=0;
  for(auto* p=head;p;p=p->next)++count;
  return count;
}
template<class Node>
constexpr unsigned KeyRuns(const Node* head) noexcept {
  if(!head)return 0;
  unsigned count=1,key=head->key;
  for(auto* p=head->next;p;p=p->next)
    if(p->key!=key){key=p->key;++count;}
  return count;
}
template<class Node>
constexpr bool Equal(const Node* a,const Node* b) noexcept {
  while(a){
    if(!b || a->key!=b->key || a->value!=b->value)return false;
    a=a->next;b=b->next;
  }
  return !b;
}
template<class Node,class Value>
constexpr const Node* FindValue(const Node* head,Value value) noexcept {
  for(auto* p=head;p;p=p->next)if(p->value==value)return p;
  return nullptr;
}
template<class Node,class Value>
constexpr const Node* NextEqual(const Node& node,Value* out) noexcept {
  const Node* p=node.next;
  if(!p || p->key!=node.key)return nullptr;
  if(out)*out=p->value;
  return p;
}
template<class Node,class Value>
constexpr const Node* PreviousEqual(const Node* head,const Node& node,Value* out) noexcept {
  if(&node==head)return nullptr;
  const Node* p=node.previous;
  if(!p || p->key!=node.key)return nullptr;
  if(out)*out=p->value;
  return p;
}
} // namespace hulk::eor::ordered_table
