#pragma once
#include <stddef.h>

namespace hulk::eor::original32 {
// Layout witnesses for the original 32-bit images, not live native objects.
// Address fields are integer tokens. Decode original PC little-endian or USA
// big-endian bytes before using the values; never cast guest memory to these
// types on a host with a different byte order or pointer representation.
using Word=unsigned int;
using Half=unsigned short;
using Byte=unsigned char;
static_assert(sizeof(Word)==4 && sizeof(Half)==2 && sizeof(Byte)==1);
struct ClassDescriptorPrefix {
  Word callbacks[3];
  Word name;
  Word name_hash;
  Half registration_word;
  Half type_index;
  Word parent,left,right,previous;
  Word auxiliary;
};
// PC 006055A0 and USA 826C35C0 initialize these fields. The prefix
// ends at the last observed store; descriptor tail/layout is not inferred.
static_assert(offsetof(ClassDescriptorPrefix,callbacks)==0);
static_assert(offsetof(ClassDescriptorPrefix,name)==12);
static_assert(offsetof(ClassDescriptorPrefix,name_hash)==16);
static_assert(offsetof(ClassDescriptorPrefix,registration_word)==20);
static_assert(offsetof(ClassDescriptorPrefix,type_index)==22);
static_assert(offsetof(ClassDescriptorPrefix,parent)==24);
static_assert(offsetof(ClassDescriptorPrefix,left)==28);
static_assert(offsetof(ClassDescriptorPrefix,right)==32);
static_assert(offsetof(ClassDescriptorPrefix,previous)==36);
static_assert(offsetof(ClassDescriptorPrefix,auxiliary)==40);
static_assert(sizeof(ClassDescriptorPrefix)==44);

// PC 005FD830 / USA 826B21C0; verified factory request is 12 bytes.
struct Attribute { Word vtable, references, observer_head; };
static_assert(sizeof(Attribute)==12 && offsetof(Attribute,references)==4 && offsetof(Attribute,observer_head)==8);
// PC 005FD900 / USA 826B2088. No size claim beyond the observed prefix.
struct ObserverPrefix { Word vtable, next; };
static_assert(offsetof(ObserverPrefix,next)==4);
struct IntAttribute { Attribute base; Word value_bits; };
struct FloatAttribute { Attribute base; Word value_bits; };
struct BoolAttribute { Attribute base; Byte value; Byte unknown_tail[3]; };
static_assert(sizeof(IntAttribute)==16 && offsetof(IntAttribute,value_bits)==12);
static_assert(sizeof(FloatAttribute)==16 && offsetof(FloatAttribute,value_bits)==12);
static_assert(sizeof(BoolAttribute)==16 && offsetof(BoolAttribute,value)==12);
// USA 826C3660..826C3758 and verified 12-byte node allocator.
struct PointerList { Word head; };
struct PointerListNode { Word value, previous, next; };
static_assert(sizeof(PointerList)==4 && offsetof(PointerList,head)==0);
static_assert(sizeof(PointerListNode)==12 && offsetof(PointerListNode,previous)==4 && offsetof(PointerListNode,next)==8);

// ESharedAnimManager derives from EStorable in both originals. The PC
// factories 004C1520/004C1560 and USA factories 822FE590/822FE608
// construct identical 20-byte objects. Each initializes two 8-byte
// subobjects at +4 and +12 via PC 004338C0 / USA 826B1838. The role of
// each individual word and the full owning-container API remain open.
struct SharedAnimPair { Word word0,word1; };
struct SharedAnimManager { Word vtable; SharedAnimPair pair0,pair1; };
static_assert(sizeof(SharedAnimPair)==8 && offsetof(SharedAnimPair,word1)==4);
static_assert(sizeof(SharedAnimManager)==20 && offsetof(SharedAnimManager,pair0)==4 &&
              offsetof(SharedAnimManager,pair1)==12);

// Ordered-table nodes: PC 005FCD20/005FD520/005FD540 and USA
// 826B0C60/826B1770/826B1790/826B17D0. Two search-tree links,
// tagged parent, ordered-chain predecessor/successor, key and payload.
// The first chain node's predecessor can denote the last node.
struct OrderedTableNode { Word child0,child1,tagged_parent,previous,next,key,value; };
static_assert(sizeof(OrderedTableNode)==28 && offsetof(OrderedTableNode,tagged_parent)==8 &&
              offsetof(OrderedTableNode,previous)==12 && offsetof(OrderedTableNode,next)==16 &&
              offsetof(OrderedTableNode,key)==20 && offsetof(OrderedTableNode,value)==24);
struct OrderedTable { Word head,root; };
static_assert(sizeof(OrderedTable)==8 && offsetof(OrderedTable,root)==4);

// Same slot positions in four confirmed original attribute vtables.
// Only named roles have been independently decoded; the remaining slots
// deliberately retain numeric identities until their contracts are proven.
enum class AttributeSlot : unsigned { TypeName=10, TypeCode=11, TruthOrRaw=16, AssignOrNotify=17 };
} // namespace hulk::eor::original32
