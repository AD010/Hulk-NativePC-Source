#pragma once
#include "eor_anim_weight.h"
#include "eor_anim_track_control.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalAnimationWeightControl() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  TrackWeightState weight{-2.f,0.f,0.f,0.f,0.f,0.f,0.f,99.f,0.f,0.f,3};
  std::vector<bool> activation;
  auto activate=[&](bool on){activation.push_back(on);weight.sentinel92=5.f;};
  ApplyTrackWeight(weight,1.f,256u,activate);
  check(weight.sentinel92==-1.f && weight.weight100==1.f && weight.mode204==3 && activation==std::vector<bool>{true});
  ApplyTrackWeight(weight,0.f,1u,activate);
  check(weight.mode204==0 && weight.sentinel92==5.f && (activation==std::vector<bool>{true,false}));
  activation.clear();SetTrackWeightTarget(weight,-0.f,2.f,3.f,activate);
  check(activation.empty() && weight.mode204==0);
  SetTrackWeightTarget(weight,2.f,3.f,4.f,activate);
  check(weight.mode204==2 && weight.parameter104==3.f && weight.parameter108==4.f && weight.weight100==0.f);
  BlendTrackWeight(weight,1.f,2.f,3.f,4.f,activate);
  check(weight.mode204==1 && weight.duration124==2.f && weight.start116==0.f && weight.target120==1.f);
  BlendTrackWeight(weight,2.f,0.f,3.f,4.f,activate);
  check(weight.mode204==0 && weight.weight100==2.f && weight.duration124==2.f);
  float frame=123.f;
  check(SynchronizeTrackFrame(4.f,5,0.f,9,frame) && frame==8.f);
  check(SynchronizeTrackFrame(4.f,5,.25f,9,frame) && frame==2.f);
  check(SynchronizeTrackFrame(0.f,5,-.25f,9,frame) && frame==6.f);
  check(!SynchronizeTrackFrame(1.f,1,0.f,9,frame) && frame==6.f);

  using Event=std::array<std::uintptr_t,4>;
  struct Ops {
    std::vector<Event> events;
    std::uint32_t link=11u,active=0;
    std::uintptr_t resource=7;
    bool nested_empty=true;
    float frame=0,offset=0;
    void Record(std::uintptr_t a,std::uintptr_t b=0,std::uintptr_t c=0,std::uintptr_t d=0){events.push_back({a,b,c,d});}
    std::uintptr_t FindPrimary(std::uint32_t key){Record(1,key);return key==10?100u:key==11?110u:key==12?120u:0u;}
    std::uint32_t LinkIndex(std::uintptr_t){return link;}
    void EraseNested(std::uintptr_t tr,std::uint32_t key){Record(2,tr,key);}
    void InsertNested(std::uintptr_t tr,std::uint32_t key,std::uintptr_t owner,std::uint32_t flag){if(flag)std::abort();Record(3,tr,key,owner);}
    void SetLinkIndex(std::uintptr_t,std::uint32_t key){link=key;}
    void SetLinkOffset(std::uintptr_t,float value){offset=value;}
    std::uint32_t ActiveFlag(std::uintptr_t){return active;}
    std::uintptr_t TrackResource(std::uintptr_t){return resource;}
    void CreateScratch(std::uintptr_t tr){Record(4,tr);}
    std::uint32_t TrackKey(std::uintptr_t){return 10;}
    void InsertActive(std::uint32_t key,std::uintptr_t tr,std::uint32_t flag){Record(5,key,tr,flag);}
    void ActivateRelated(std::uintptr_t tr,std::uint32_t flag){Record(6,tr,flag);}
    float SynchronizedFrame(std::uintptr_t tr,std::uintptr_t previous){Record(7,tr,previous);return 9.f;}
    void SetFrame(std::uintptr_t,float value){frame=value;}
    bool NestedEmpty(std::uintptr_t){return nested_empty;}
    void ClearScratch(std::uintptr_t tr){Record(8,tr);}
    void EraseActive(std::uint32_t key){Record(9,key);}
    void SetActiveFlag(std::uintptr_t,std::uint8_t flag){active=flag;}
    void RestoreDestructorType(){Record(10);}
    void ResetSource(){Record(11);}
    void ClearList(unsigned offset_bytes){Record(12,offset_bytes);}
    void ClearTable(unsigned offset_bytes){Record(13,offset_bytes);}
    std::uintptr_t RemainingResource(){return resource;}
    void ReleaseResource(std::uintptr_t h){Record(14,h);}
    void ClearResourceField(){resource=0;}
  } ops;
  check(ResetTrackLink(10,12,.25f,ops));
  check((ops.events==std::vector<Event>{{1,10,0,0},{1,11,0,0},{2,110,10,0},{1,12,0,0},{3,120,10,100}}));
  check(ops.link==12 && ops.offset==.25f);
  ops.events.clear();check(SetTrackActivity(100,257,ops));
  check((ops.events==std::vector<Event>{{4,100,0,0},{5,10,100,0},{1,12,0,0},{6,120,1,0},{7,100,120,0}}));
  check(ops.active==1 && ops.frame==9.f);
  ops.events.clear();check(SetTrackActivity(100,1,ops) && ops.events.empty());
  ops.nested_empty=false;check(SetTrackActivity(100,0,ops) && ops.events.empty() && ops.active==0);
  ops.active=1;ops.nested_empty=true;check(SetTrackActivity(100,0,ops));
  check((ops.events==std::vector<Event>{{8,100,0,0},{9,10,0,0}}));
  ops.events.clear();DestroyAnimationObject(ops);
  check((ops.events==std::vector<Event>{{10,0,0,0},{11,0,0,0},{12,160,0,0},{12,64,0,0},{13,56,0,0},{13,48,0,0},{14,7,0,0}}));
  check(ops.resource==0);
}
