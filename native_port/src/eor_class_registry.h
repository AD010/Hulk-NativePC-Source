#pragma once
#include "eor_crc32.h"
#include <array>
#include <optional>
#include <string_view>

namespace hulk::eor::reflection {
// PC/checkpoint class-registry key: IEEE CRC32 over the raw ASCII class
// name. This is not the USA metadata+0x10 digest generated at 0x826C0000
// (which uses a separate .data lookup table), nor the resource-name CRC.
// Original name strings are ASCII and NUL-terminated. Reject unsupported
// high bytes rather than reproducing the signed-table-index overread.
inline constexpr std::optional<uint32_t> ClassNameHash(std::string_view name) noexcept {
  Crc32 crc;
  for(unsigned char c:name) {
    if(!c)break;
    if(c>=128u)return {};
    const auto byte=std::byte(c);
    crc.Update(std::span<const std::byte>(&byte,1));
  }
  return crc.Value();
}
// Semantic fields of the original 32-bit class metadata. This is NOT a
// packed guest layout, nor the layout of any instantiated EStorable class.
// The native callback bodies and their precise signatures are not yet
// recovered for all classes; keep these slots opaque and never invoke them.
using FactoryCallback=void(*)();
struct ClassDescriptor {
  std::array<FactoryCallback,3> callbacks{}; // original +00,+04,+08
  std::string_view name;                    // +0c
  uint32_t name_hash=0;                     // +10
  uint16_t registration_word=0;             // +14, meaning not yet assigned
  uint16_t type_index=0xffffu;              // +16
  ClassDescriptor* parent=nullptr;           // +18
  ClassDescriptor* left=nullptr;             // +1c
  ClassDescriptor* right=nullptr;            // +20
  ClassDescriptor* previous=nullptr;         // +24
  uintptr_t auxiliary=0;                    // +28, meaning not yet assigned
};
// Native reconstruction of the shared registry algorithms:
// PC 006055A0 / USA 826C35C0: initialize and register;
// PC 006054D0 / USA 826C34D0: prepend, then insert by unsigned CRC;
// PC 00605550 / USA 826C3558: lookup;
// PC 00605580 / USA 826C3598: inheritance test.
// Descriptors and name bytes must have stable lifetimes. Like the original
// startup registry, this is single-owner, and has no concurrent mutation.
class ClassRegistry {
 public:
  ClassRegistry()=default;
  ClassRegistry(const ClassRegistry&)=delete;
  ClassRegistry& operator=(const ClassRegistry&)=delete;
  // False only on unsupported input or re-registering the same object.
  // A distinct descriptor with the same hash is registered in the list
  // and counted, but the first descriptor remains in the search tree.
  bool Register(ClassDescriptor& node,std::string_view name,
                std::array<FactoryCallback,3> callbacks,uint16_t registration_word,
                ClassDescriptor* parent) noexcept {
    const auto hash=ClassNameHash(name);
    if(!hash)return false;
    for(auto* existing=head_;existing;existing=existing->previous)
      if(existing==&node)return false;
    node.callbacks=callbacks;node.name=name;node.name_hash=*hash;
    node.registration_word=registration_word;node.type_index=0xffffu;
    node.parent=parent==&node?nullptr:parent;node.auxiliary=0;
    ++count_;
    node.previous=head_;head_=&node;
    auto** edge=&root_;
    while(*edge) {
      if(node.name_hash==(*edge)->name_hash)return true;
      edge=node.name_hash<(*edge)->name_hash?&(*edge)->left:&(*edge)->right;
    }
    node.left=node.right=nullptr;*edge=&node;
    return true;
  }
  const ClassDescriptor* Find(uint32_t hash) const noexcept {
    auto* node=root_;
    while(node && node->name_hash!=hash)
      node=hash<node->name_hash?node->left:node->right;
    return node;
  }
  static bool IsA(const ClassDescriptor* node,const ClassDescriptor* base) noexcept {
    // Valid original registry metadata has an acyclic single-parent chain.
    // Null is not a class descriptor; do not dereference it on native hosts.
    if(!base)return false;
    for(;node;node=node->parent)if(node==base)return true;
    return false;
  }
  const ClassDescriptor* Head() const noexcept {return head_;}
  const ClassDescriptor* Root() const noexcept {return root_;}
  size_t Count() const noexcept {return count_;}
 private:
  ClassDescriptor* root_=nullptr;
  ClassDescriptor* head_=nullptr;
  size_t count_=0;
};
} // namespace hulk::eor::reflection
