#include "../native_port/src/eor_original_resolve_reuse.h"
#include <cstdlib>
#include <map>
using hulk::eor::gpu::OriginalResolveReuse;
static void Check(bool v){if(!v)std::abort();}
static void TestExactRegions(){
  using Region=OriginalResolveReuse::Region;
  using Key=std::optional<Region>;
  const Region a{0,0,1024,1024,0,0},b{0,0,1024,1024,1024,0};
  OriginalResolveReuse cache,depth;
  cache.ColorWritten(1);
  cache.ResolvedExact(1,2,a);
  Check(cache.CanReuseExact(1,2,a));
  Check(!cache.CanReuseExact(1,2,b) && !cache.CanReuse(1,2,true));
  Check(!depth.CanReuseExact(1,2,a));
  depth.ColorWritten(1);depth.ResolvedExact(1,2,b);
  cache.ColorWritten(1);
  Check(!cache.CanReuseExact(1,2,a) && depth.CanReuseExact(1,2,b));
  cache.ResolvedExact(1,2,a);cache.ColorWritten(2);
  Check(!cache.CanReuseExact(1,2,a));
  cache.ResolvedExact(1,2,b);cache.Resolved(1,2,false);
  Check(!cache.CanReuseExact(1,2,b));
  cache.ResolvedExact(1,2,a);cache.Resolved(1,2,true);
  Check(!cache.CanReuseExact(1,2,a) && cache.CanReuse(1,2,true));
  cache.ResolvedExact(1,1,a);
  Check(!cache.CanReuseExact(1,1,a) && !cache.CanReuse(1,2,true));
  cache.Reset();Check(!cache.CanReuseExact(1,2,a));
  // Unbounded independent reference: test both bounded and overflowing
  // owner sets, overlapping copies, unknown partial writes and resets.
  for(uint32_t width:{16u,80u}){
    cache.Reset();
    uint32_t rng=0xd9b05143u;
    const auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
    std::map<uint32_t,uint64_t> writes;
    struct Snapshot {uint32_t source;uint64_t from,to;Key region;};
    std::map<uint32_t,Snapshot> snapshots;
    for(unsigned i=0;i<200000u;++i){
      const uint32_t src=1u+next()%width,dst=1u+next()%width;
      const uint32_t op=next()%8u;
      const uint32_t region_id=next()%5u;
      Key key;
      if(region_id)key=Region{0,0,16,16,int32_t(region_id*16u),0};
      if(op==0){cache.ColorWritten(src);++writes[src];}
      else if(op==1 || op==2){
        const auto before=writes[src];
        cache.ResolvedExact(src,dst,key);++writes[dst];
        if(before && src!=dst)snapshots.insert_or_assign(dst,Snapshot{src,before,writes[dst],key});
        else snapshots.erase(dst);
      } else if(op==3){cache.Resolved(src,dst,false);++writes[dst];snapshots.erase(dst);}
      else if(op==4){cache.ColorWritten(dst);++writes[dst];}
      else if(op==5 && i%257u==0u){cache.Reset();writes.clear();snapshots.clear();}
      else {
        const auto at=snapshots.find(dst);
        const bool expected=src!=dst && writes[src] && at!=snapshots.end() &&
            at->second.source==src && at->second.from==writes[src] &&
            at->second.to==writes[dst] && at->second.region==key;
        const bool actual=cache.CanReuseExact(src,dst,key);
        Check(!actual || expected);
        if(width==16u)Check(actual==expected);
      }
    }
  }
}
static void TestScratchOwners(){
  OriginalResolveReuse cache;
  cache.ColorWritten(1);
  cache.ScratchResolved(1,101);
  Check(cache.CanReuseScratch(1,101));
  Check(!cache.CanReuseScratch(1,102));
  cache.ScratchResolved(1,102);
  Check(cache.CanReuseScratch(1,101) && cache.CanReuseScratch(1,102));
  cache.DrawColorWritten(1,0);
  Check(cache.CanReuseScratch(1,101) && cache.CanReuseScratch(1,102));
  cache.ColorWritten(1);
  Check(!cache.CanReuseScratch(1,101) && !cache.CanReuseScratch(1,102));
  cache.ScratchResolved(1,101);
  cache.ColorWritten(2);cache.ScratchResolved(2,101);
  Check(!cache.CanReuseScratch(1,101) && cache.CanReuseScratch(2,101));
  cache.ScratchResolved(0,101);
  Check(!cache.CanReuseScratch(2,101));
  cache.ScratchResolved(2,0);Check(!cache.CanReuseScratch(2,0));
  cache.ScratchResolved(2,101);cache.Reset();
  cache.ColorWritten(2);Check(!cache.CanReuseScratch(2,101));
  for(uint32_t width:{16u,96u}){
    cache.Reset();uint32_t rng=0x628aa19bu;
    const auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
    std::map<uint32_t,uint64_t> writes;
    struct Copy {uint32_t backing;uint64_t generation;};
    std::map<uint32_t,Copy> scratch;
    for(unsigned i=0;i<200000;++i){
      const auto backing=1u+next()%width,owner=101u+next()%width,op=next()%5u;
      if(op==0){cache.ColorWritten(backing);++writes[backing];}
      else if(op==1){cache.ScratchResolved(backing,owner);scratch[owner]={backing,writes[backing]};}
      else if(op==2 && i%257u==0u){cache.Reset();writes.clear();scratch.clear();}
      else {
        const auto at=scratch.find(owner);
        const bool expected=writes[backing] && at!=scratch.end() &&
            at->second.backing==backing && at->second.generation==writes[backing];
        const bool actual=cache.CanReuseScratch(backing,owner);
        Check(!actual || expected);if(width==16u)Check(actual==expected);
      }
    }
  }
}
int main(){
  TestScratchOwners();
  TestExactRegions();
  OriginalResolveReuse cache;
  Check(!cache.CanReuse(1,2,true));
  cache.ColorWritten(1);cache.Resolved(1,2,true);Check(cache.CanReuse(1,2,true));
  Check(!cache.CanReuse(1,2,false));
  cache.ColorWritten(3);Check(cache.CanReuse(1,2,true));
  cache.Resolved(3,2,true);Check(!cache.CanReuse(1,2,true));Check(cache.CanReuse(3,2,true));
  cache.Resolved(3,2,false);Check(!cache.CanReuse(3,2,true));
  cache.Resolved(1,2,true);cache.ColorWritten(1);Check(!cache.CanReuse(1,2,true));
  cache.Resolved(1,2,true);cache.DrawColorWritten(1,0);Check(cache.CanReuse(1,2,true));
  cache.DrawColorWritten(1,{});Check(!cache.CanReuse(1,2,true));
  cache.Resolved(1,2,true);cache.ColorWritten(2);Check(!cache.CanReuse(1,2,true));
  cache.Resolved(1,2,true);cache.Resolved(2,3,true);Check(cache.CanReuse(2,3,true));
  cache.ColorWritten(2);Check(!cache.CanReuse(1,2,true));Check(!cache.CanReuse(2,3,true));
  cache.Reset();Check(!cache.CanReuse(1,2,true));
  // A 17th texture no longer drops unrelated verified resolves.
  cache.ColorWritten(1);cache.Resolved(1,2,true);
  for(uint32_t id=3;id<=64;++id)cache.ColorWritten(id);
  Check(cache.CanReuse(1,2,true));
  // Evict the oldest write, then reintroduce it: no stale generation reuse.
  cache.ColorWritten(65);Check(!cache.CanReuse(1,2,true));
  cache.ColorWritten(1);Check(!cache.CanReuse(1,2,true));
  cache.Resolved(1,2,true);Check(cache.CanReuse(1,2,true));
  cache.Resolved(1,2,false);Check(!cache.CanReuse(1,2,true));
  cache.Reset();
  // Partial copies to different destinations share source scratch only
  // across a verified unchanged color epoch, not a destination epoch.
  Check(!cache.CanReuseScratch(1));
  cache.ScratchResolved(1);Check(!cache.CanReuseScratch(1));
  cache.ColorWritten(1);cache.ScratchResolved(1);Check(cache.CanReuseScratch(1));
  cache.Resolved(1,2,false);Check(cache.CanReuseScratch(1));
  cache.Resolved(1,3,false);Check(cache.CanReuseScratch(1));
  cache.DrawColorWritten(1,0);Check(cache.CanReuseScratch(1));
  cache.DrawColorWritten(1,{});Check(!cache.CanReuseScratch(1));
  cache.ScratchResolved(1);cache.ColorWritten(1);Check(!cache.CanReuseScratch(1));
  cache.ScratchResolved(1);Check(cache.CanReuseScratch(1));
  cache.Reset();Check(!cache.CanReuseScratch(1));
  cache.ColorWritten(1);cache.ScratchResolved(1);
  for(uint32_t id=2;id<=65;++id)cache.ColorWritten(id);
  Check(!cache.CanReuseScratch(1));
  cache.ColorWritten(1);Check(!cache.CanReuseScratch(1));
  cache.ScratchResolved(1);Check(cache.CanReuseScratch(1));
  cache.Resolved(2,1,true);Check(!cache.CanReuseScratch(1));
  cache.Reset();
  // Compare against an unbounded reference model. With <=64 active image
  // identities and <=64 resolve destinations all valid hits must survive.
  // Above capacity false negatives are allowed, false positives never are.
  for(uint32_t width:{20u,48u}){
    cache.Reset();uint32_t rng=0x12345678u;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
    std::map<uint32_t,uint64_t> generation;
    struct ResolveState {uint32_t source;uint64_t source_gen,dest_gen;
      bool operator==(const ResolveState&) const=default;};
    std::map<uint32_t,ResolveState> result;
    for(unsigned i=0;i<100000;++i){
      const auto source=1u+next()%width,dest=100u+next()%width,op=next()%6u;
      if(op==0){cache.ColorWritten(source);++generation[source];}
      else if(op==1){cache.Resolved(source,dest,true);++generation[dest];result[dest]={source,generation[source],generation[dest]};}
      else if(op==2){cache.Resolved(source,dest,false);++generation[dest];result.erase(dest);}
      else if(op==3){cache.ColorWritten(dest);++generation[dest];}
      else if(op==4){cache.Resolved(dest,source,true);++generation[source];result[source]={dest,generation[dest],generation[source]};}
      else {
        const bool expected=generation[source]!=0 && result.contains(dest) &&
            result.at(dest)==ResolveState{source,generation[source],generation[dest]};
        const bool actual=cache.CanReuse(source,dest,true);
        Check(!actual||expected);if(width==20)Check(actual==expected);
        Check(!cache.CanReuse(source,dest,false));
      }
    }
  }
}
