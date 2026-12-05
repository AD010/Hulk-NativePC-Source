#pragma once
#include <cstddef>
#include <new>
#include <type_traits>

namespace hulk::eor {
// Shared original EoR pointer-list operations, PC 00605610..0060582D
// and USA 826C3660..826C3B70. Names are reconstructed, not original symbols.
// Original nodes are three 32-bit words: value, previous, next. Native
// nodes use host pointers. The head's previous pointer denotes the tail;
// the tail's next pointer is null. All node arguments must belong to this
// list. The original routines do not check membership or support races.
template<class T>
class PointerList {
 public:
  struct Node {T* value;Node* previous;Node* next;};
  PointerList()=default;
  PointerList(const PointerList&)=delete;
  PointerList& operator=(const PointerList&)=delete;
  ~PointerList(){Clear();}
  Node* Head() const noexcept {return head_;}
  Node* Tail() const noexcept {return head_?head_->previous:nullptr;}
  // PC 605660 / USA 826C37B0: allocate a node, leave unchanged on failure.
  Node* PushFront(T* value) noexcept {
    auto* node=new(std::nothrow) Node{value,nullptr,head_};if(!node)return nullptr;
    if(head_) {node->previous=head_->previous;head_->previous=node;}
    else node->previous=node;
    head_=node;return node;
  }
  // PC 6056A0 / USA 826C3828.
  Node* PushBack(T* value) noexcept {
    auto* node=new(std::nothrow) Node{value,nullptr,nullptr};if(!node)return nullptr;
    if(head_) {
      auto* tail=head_->previous;head_->previous=node;
      node->previous=tail;tail->next=node;
    } else {node->previous=node;head_=node;}
    return node;
  }
  // PC 605740 / USA 826C3968. Before must be a live member.
  Node* InsertBefore(Node& before,T* value) noexcept {
    auto* node=new(std::nothrow) Node{value,before.previous,&before};if(!node)return nullptr;
    if(&before==head_)head_=node;
    else before.previous->next=node;
    before.previous=node;return node;
  }
  // USA 826C36F8 (link leaf) / 826C39D0 (allocating wrapper).
  // Both paths of the conditional converge on the same previous-pointer
  // store: next->previous for middle insertion, head->previous for tail.
  Node* InsertAfter(Node& after,T* value) noexcept {
    auto* node=new(std::nothrow) Node{value,&after,after.next};if(!node)return nullptr;
    if(after.next)after.next->previous=node;
    else head_->previous=node;
    after.next=node;return node;
  }
  // PC 605610 / USA 826C3760. Removes the node, not its payload.
  void Erase(Node& node) noexcept {
    if(node.next)node.next->previous=node.previous;
    else head_->previous=node.previous;
    if(head_==&node)head_=node.next;
    else node.previous->next=node.next;
    delete &node;
  }
  // PC 605780 / USA 826C3A30: original frees nodes tail-to-head.
  void Clear() noexcept {
    auto* node=Tail();
    while(node) {
      auto* previous=node==head_?nullptr:node->previous;
      delete node;node=previous;
    }
    head_=nullptr;
  }
  // PC 6057C0 / USA 826C3AB8: first release ALL values tail-to-head,
  // then clear nodes. The caller supplies the recovered owning allocator.
  // The nonthrowing callback must not mutate this list.
  template<class Release>
  void ClearAndRelease(Release release) noexcept {
    static_assert(std::is_nothrow_invocable_v<Release&,T*>);
    for(auto* node=Tail();node;) {
      release(node->value);
      node=node==head_?nullptr:node->previous;
    }
    Clear();
  }
  // PC 6057F0 / USA 826C3B30. Count is walked, not cached.
  std::size_t Count() const noexcept {
    std::size_t count=0;for(auto* node=head_;node;node=node->next)++count;return count;
  }
  // PC 605810 / USA 826C3B50. First equal pointer, including null.
  Node* Find(T* value) const noexcept {
    for(auto* node=head_;node;node=node->next)if(node->value==value)return node;
    return nullptr;
  }
 private:
  Node* head_=nullptr;
};
} // namespace hulk::eor
