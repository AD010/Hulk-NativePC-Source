#pragma once
#include <cstdint>

namespace hulk::eor::ordered_table {
// Native intrusive node; storage is provided by the caller. Original 32-bit
// layout uses the low two parent bits as tag (0 black, 1 red, 2 duplicate).
struct InsertNode {
  InsertNode* child[2]{};
  InsertNode* parent=nullptr;
  unsigned tag=0;
  InsertNode* previous=nullptr;
  InsertNode* next=nullptr;
  uint32_t key=0,value=0;
};
struct InsertTable {
  InsertNode* head=nullptr;
  InsertNode* root=nullptr;
  // Original USA 826B09A0: return exact key or last visited tree node.
  InsertNode* SearchHint(uint32_t key) const noexcept {
    InsertNode* last=nullptr;
    for(auto* p=root;p;){last=p;if(key==p->key)break;p=p->child[key>p->key];}
    return last;
  }
  // USA 826B0C60 after allocation, PC 005FCD90. The supplied node must be
  // fresh and not belong to any table. Key order is unsigned. Duplicate
  // values are inserted immediately after the representative (LIFO).
  void Insert(InsertNode& node,uint32_t key,uint32_t value) noexcept {
    auto* hint=SearchHint(key);
    node={};node.key=key;node.value=value;
    if(hint && hint->key==key){node.tag=2;LinkAfter(*hint,node);return;}
    if(!hint){root=&node;Append(node);return;}
    const unsigned side=key>hint->key;
    if(side==0)LinkBefore(*hint,node);
    else {
      if(hint->next && hint->next->tag==2){
        // Original uses tree successor (826B09D8), not a linear duplicate scan.
        if(auto* successor=TreeSuccessor(*hint))LinkBefore(*successor,node);
        else Append(node);
      } else LinkAfter(*hint,node);
    }
    hint->child[side]=&node;node.parent=hint;node.tag=1;
    auto* p=&node;
    while(p->parent && p->parent->tag==1 && p->parent->parent){
      auto* parent=p->parent;auto* grand=parent->parent;
      const unsigned dir=grand->child[1]==parent;
      auto* uncle=grand->child[1-dir];
      if(uncle && uncle->tag==1){parent->tag=0;uncle->tag=0;grand->tag=1;p=grand;continue;}
      if(parent->child[1-dir]==p){Rotate(parent,dir);p=parent;parent=p->parent;}
      parent->tag=0;grand->tag=1;Rotate(grand,1-dir);break;
    }
    root->tag=0;
  }
  // USA 826B1050..826B1148, PC 005FD070. Only the two duplicate
  // removal paths are recovered here. Ordinary tree deletion is not.
  // Caller owns detached node storage and must not reuse it until return.
  bool TryEraseDuplicate(InsertNode& node) noexcept {
    auto* next=node.next;
    if(node.tag!=2 && (!next || next->tag!=2))return false;
    if(next)next->previous=node.previous;else head->previous=node.previous;
    if(head==&node)head=next;else node.previous->next=next;
    if(node.tag==2)return true;
    // Promote the first duplicate, preserving the original tree shape/color.
    next->parent=node.parent;next->tag=node.tag;
    for(unsigned side=0;side<2;++side){
      next->child[side]=node.child[side];
      if(next->child[side])next->child[side]->parent=next;
    }
    if(node.parent)node.parent->child[node.parent->child[1]==&node]=next;
    else root=next;
    return true;
  }
 private:
  static InsertNode* TreeSuccessor(InsertNode& node) noexcept {
    if(auto* p=node.child[1]){while(p->child[0])p=p->child[0];return p;}
    auto* p=&node;auto* parent=p->parent;
    while(parent && parent->child[1]==p){p=parent;parent=p->parent;}
    return parent;
  }
  void Append(InsertNode& n) noexcept {
    if(!head){head=&n;n.previous=&n;}else LinkAfter(*head->previous,n);
  }
  void LinkBefore(InsertNode& at,InsertNode& n) noexcept {
    n.previous=at.previous;n.next=&at;
    if(head==&at)head=&n;else at.previous->next=&n;
    at.previous=&n;
  }
  void LinkAfter(InsertNode& at,InsertNode& n) noexcept {
    n.previous=&at;n.next=at.next;
    if(at.next)at.next->previous=&n;else head->previous=&n;
    at.next=&n;
  }
  // dir=0 rotates left, dir=1 rotates right.
  void Rotate(InsertNode* p,unsigned dir) noexcept {
    auto* q=p->child[1-dir];auto* parent=p->parent;
    p->child[1-dir]=q->child[dir];
    if(p->child[1-dir])p->child[1-dir]->parent=p;
    q->child[dir]=p;p->parent=q;q->parent=parent;
    if(parent)parent->child[parent->child[1]==p]=q;else root=q;
  }
};
} // namespace hulk::eor::ordered_table
