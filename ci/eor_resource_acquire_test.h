#pragma once
#include "eor_resource_acquire.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalResourceAcquire() {
  using namespace hulk::eor::resource;
  using U=std::uint32_t;
  using Event=std::array<U,8>;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> mem{{0x4018,0x2000},{0x2010,2},{0x2008,0},{0x200c,0},{0x4118,0},{0x5020,0x6000}};
    std::vector<Event> trace;
    U cached=0,pending=0,resolved=1,loaded=0x2000;
    void EventRecord(U a,U b=0,U c=0,U d=0,U e=0,U f=0,U g=0,U h=0){trace.push_back({a,b,c,d,e,f,g,h});}
    U ReadWord(U a){return mem.at(a);}
    void WriteWord(U a,U v){mem.at(a)=v;}
    void Lock(U a,U f){EventRecord(1,a,f);}
    void Unlock(U a){EventRecord(2,a);}
    U FindNode(U table,U key,U flags){EventRecord(3,table,key,flags);return table==0x3020u?cached:pending;}
    void InsertKey(U table,U key,U value,U flag){EventRecord(4,table,key,value,flag);if(table==0x3028u){pending=0x4100u;mem.at(pending+24u)=value;}}
    void EraseNode(U table,U node){EventRecord(5,table,node);pending=0;}
    void NotifyFactory(U factory,U arg,U flag){EventRecord(6,factory,arg,flag);}
    U FactoryLocation(U factory){EventRecord(7,factory);return 0x12345678u;}
    U ResolveResource(U manager,U key,OriginalResourceResolution& r){EventRecord(8,manager,key,r.location,r.argument,r.unused,r.group);r={0x20000u,0x20004u,0x20008u,3u};return resolved;}
    U FindGroup(U manager,U group){EventRecord(9,manager,group);return 0x5000u;}
    void PrepareGroup(U manager,U group,U flag){EventRecord(10,manager,group,flag);}
    U LoadResource(U manager,U key,U source,U location,U arg,U mode){EventRecord(11,manager,key,source,location,arg,mode);return loaded;}
    void PublishResource(U resource){EventRecord(12,resource);}
  } ops;
  constexpr U manager=0x3000,resource=0x2000,key=17,factory=0x7000;
  check(AcquireOriginalResource(manager,0,factory,123,1,ops)==0 && ops.trace.empty());
  ops.cached=0x4000;
  check(AcquireOriginalResource(manager,key,factory,123,1,ops)==resource);
  check(ops.mem.at(resource+16u)==3u);
  check((ops.trace==std::vector<Event>{{1,0x3004,0xffffffffu},{3,0x3020,key},{2,0x3004},{6,factory,123,1}}));
  ops=Ops{};ops.resolved=256u;
  check(AcquireOriginalResource(manager,key,0,0,1,ops)==0);
  check((ops.trace==std::vector<Event>{{1,0x3004,0xffffffffu},{3,0x3020,key},{2,0x3004},{8,manager,key}}));
  ops=Ops{};
  check(AcquireOriginalResource(manager,key,0,0,1,ops)==resource);
  check((ops.trace==std::vector<Event>{{1,0x3004,0xffffffffu},{3,0x3020,key},{2,0x3004},{8,manager,key},
    {9,manager,3},{10,manager,3},{1,0x3004,0xffffffffu},{3,0x3028,key},{4,0x3028,key,1},{2,0x3004},
    {11,manager,key,0x6000,0x20000,0x20004,1},{1,0x3004,0xffffffffu},{3,0x3028,key},{5,0x3028,0x4100},
    {4,0x3020,key,resource},{2,0x3004},{12,resource}}));
  check(ops.mem.at(resource+8u)==manager && ops.mem.at(resource+12u)==key && ops.mem.at(resource+16u)==2u && !ops.pending);
  ops=Ops{};ops.pending=0x4100;ops.mem.at(0x4118)=3;ops.loaded=0;
  check(AcquireOriginalResource(manager,key,factory,123,9,ops)==0);
  check(ops.pending==0x4100 && ops.mem.at(0x4118)==4 && ops.mem.at(resource+8u)==0);
  check((ops.trace==std::vector<Event>{{1,0x3004,0xffffffffu},{3,0x3020,key},{2,0x3004},{7,factory},
    {1,0x3004,0xffffffffu},{3,0x3028,key},{2,0x3004},{11,manager,key,factory,0x12345678,123,9}}));
  ops.loaded=resource;ops.trace.clear();
  check(AcquireOriginalResource(manager,key,factory,0,9,ops)==resource);
  check(ops.pending==0x4100 && ops.mem.at(0x4118)==4 && ops.mem.at(resource+12u)==key);
}
