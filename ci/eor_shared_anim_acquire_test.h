#pragma once
#include "eor_shared_anim_acquire.h"
#include "eor_shared_anim_cache.h"
#include <cassert>
#include <vector>

inline void TestOriginalSharedAnimationAcquire() {
  using namespace hulk::eor;
  struct Payload {
    std::uintptr_t object=0;
    std::uint32_t references=0,stamp=0,variant=0;
    std::array<float,3> first_vector{},second_vector{};
  };
  struct Ops {
    std::array<Payload,32> payloads{};
    std::array<ordered_table::InsertNode,32> nodes{};
    std::uint32_t allocated=0,node_count=0,stamp=0,refreshes=0;
    std::vector<unsigned> events;
    std::uint32_t AllocatePayload(unsigned size,unsigned bucket){
      assert(size==40 && bucket==40);events.push_back(1);return ++allocated;
    }
    Payload& First(std::uint32_t h){return payloads.at(h);}
    std::uintptr_t AllocateObject(unsigned size,unsigned bucket){
      assert(size==164 && bucket==5);events.push_back(2);return allocated+100u;
    }
    std::uintptr_t ConstructObject(std::uintptr_t o){events.push_back(3);return o;}
    void SetSource(std::uintptr_t o,std::uint32_t source){assert(o && source==7);events.push_back(4);}
    void AttachKey(std::uintptr_t o,unsigned a,std::uint32_t key,unsigned b){
      assert(o && !a && key && !b);events.push_back(5);
    }
    float ReadPhase(std::uintptr_t o,unsigned a){assert(o && !a);events.push_back(6);return .25f;}
    void SetPhase(std::uintptr_t o,unsigned a,float phase,unsigned b,unsigned c){
      assert(o && !a && !b && !c && phase>=0.f && phase<=1.f);events.push_back(7);
    }
    ordered_table::InsertNode& AllocateNode(unsigned size,unsigned bucket){
      assert(size==28 && bucket==28);events.push_back(8);return nodes.at(node_count++);
    }
    std::uint32_t CurrentStamp()const{return stamp;}
    void RefreshVectors(std::uintptr_t object,std::array<float,3>& a,
                        std::array<float,3>& b,std::uintptr_t context){
      assert(object==103 && context==9);++refreshes;++stamp;a[0]+=1;b[2]-=1;
    }
  } ops;
  using shared_anim::AcquireAnimation;
  ordered_table::InsertTable first,second;
  ordered_table::InsertNode blocked{};
  second.Insert(blocked,99,1);
  assert(AcquireAnimation(first,second,99,7,1,0,ops)==0 && ops.events.empty());
  assert(AcquireAnimation(first,second,99,7,1,1,ops)==101);
  assert((ops.events==std::vector<unsigned>{1,2,3,4,5,8}));
  assert(ops.payloads[1].references==1 && ops.payloads[1].variant==0);
  ops.events.clear();
  assert(AcquireAnimation(first,second,99,7,1,0,ops)==0 && ops.events.empty());
  assert(AcquireAnimation(first,second,5,7,1,0,ops)==102);
  ops.events.clear();
  assert(AcquireAnimation(first,second,5,7,0,0,ops)==102 && ops.events.empty());
  assert(ops.payloads[2].references==2);
  assert(AcquireAnimation(first,second,5,7,2,0,ops)==103);
  assert((ops.events==std::vector<unsigned>{1,2,3,4,5,6,7,8}));
  assert(ops.payloads[3].variant==1 && ops.payloads[3].references==1);
  ops.events.clear();
  assert(AcquireAnimation(first,second,5,7,2,0,ops)==103 && ops.events.empty());
  assert(ops.payloads[3].references==2);
  assert(AcquireAnimation(first,second,5,7,2,0,ops)==102 && ops.events.empty());
  assert(ops.payloads[2].references==3);
  assert(AcquireAnimation(first,second,0,7,1,0,ops)==104);
  assert((ops.events==std::vector<unsigned>{1,2,3,4,8}));

  std::array<float,3> a{1,2,3},b{4,5,6};ops.stamp=1;
  assert(!shared_anim::QueryCachedVectors(first,5,101,a,b,9,ops));
  assert(!shared_anim::QueryCachedVectors(first,6,103,a,b,9,ops));
  assert((a==std::array<float,3>{1,2,3} && b==std::array<float,3>{4,5,6}));
  assert(shared_anim::QueryCachedVectors(first,5,103,a,b,9,ops));
  assert((a==std::array<float,3>{2,2,3} && b==std::array<float,3>{4,5,5}));
  assert(ops.refreshes==1 && ops.payloads[3].stamp==2);
  a={9,9,9};b={9,9,9};
  assert(shared_anim::QueryCachedVectors(first,5,103,a,b,9,ops));
  assert((a==std::array<float,3>{2,2,3} && b==std::array<float,3>{4,5,5}));
  ops.stamp=0;
  assert(shared_anim::QueryCachedVectors(first,5,103,a,b,9,ops));
  assert(ops.refreshes==1);

  std::array<shared_anim::VariantSlot,10> slots{};
  slots[0]={1,0xffffffffu};slots[1]={2,0};
  assert(shared_anim::SelectVariant(slots,10).handle==1);
  slots[0]={1,4};slots[1]={2,3};
  assert(shared_anim::SelectVariant(slots,10).handle==2);
  slots[1]={2,4};
  assert(shared_anim::SelectVariant(slots,10).create &&
         shared_anim::SelectVariant(slots,10).index==2);
  assert(shared_anim::SelectVariant(slots,1).handle==1);
  assert(shared_anim::VariantPhase(1,0,2,.25f)==.75f);
  assert(shared_anim::VariantPhase(0,1,2,.25f)==1.f);
}
