#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <iostream>
#include <random>
constexpr uint32_t kQueryCount=8;
constexpr int D3D12_QUERY_TYPE_OCCLUSION=0;
struct D3D12_RANGE { size_t Begin, End; };
bool FAILED(int x){return x<0;}
uint64_t ticks=0;
uint64_t GetTickCount64(){return ticks;}
void Sleep(unsigned n){ticks+=n;}
namespace latency { void Executed(){} }
template<class T> struct Ptr {T* p; T* Get() const{return p;} T* operator->() const{return p;}};
struct Fence {uint64_t completed=0; uint64_t GetCompletedValue() const{return completed;}};
struct Device {bool removed=false; int GetDeviceRemovedReason() const{return removed?-1:0;}};
struct Readback {Fence* fence; uint64_t ready=0; bool fail=false; unsigned maps=0; std::array<uint64_t,kQueryCount> data{};
  int Map(unsigned,const D3D12_RANGE* range,void** p){assert(range->End<=sizeof(data));assert(fence->completed>=ready);if(fail)return -1;++maps;*p=data.data();return 0;}
  void Unmap(unsigned,const D3D12_RANGE* range){assert(!range->Begin&&!range->End);}
};
struct ID3D12CommandList {
  bool closed=false, fail_close=false, fail_reset=false;
  std::array<bool,kQueryCount> open{},resolved{};
  std::array<uint64_t,kQueryCount> counts{};
  Readback* target=nullptr;
  void BeginQuery(int*,int,uint32_t q){assert(!closed&&!open[q]);open[q]=true;counts[q]=0;}
  void EndQuery(int*,int,uint32_t q){assert(!closed&&open[q]);open[q]=false;}
  void ResolveQueryData(int*,int,uint32_t q,int n,Readback* dst,uint64_t offset){assert(!closed&&!open[q]&&n==1&&offset==q*8ull);resolved[q]=true;dst->data[q]=counts[q];target=dst;}
  int Close(){assert(!closed&&std::none_of(open.begin(),open.end(),[](bool v){return v;}));if(fail_close)return -1;closed=true;return 0;}
  int Reset(void*,void*){assert(closed);if(fail_reset)return -1;closed=false;resolved.fill(false);target=nullptr;return 0;}
  void Draw(uint64_t n){assert(!closed);for(size_t i=0;i<open.size();++i)if(open[i])counts[i]+=n;}
};
struct Queue {ID3D12CommandList* last=nullptr; bool stall=false,fail=false; unsigned submits=0;
  void ExecuteCommandLists(unsigned n,ID3D12CommandList** lists){assert(n==1&&lists[0]->closed);last=lists[0];++submits;}
  int Signal(Fence* f,uint64_t value){assert(last);if(fail)return -1;if(last->target)last->target->ready=value;if(!stall)f->completed=value;return 0;}
};
struct Allocator {int Reset(){return 0;}};
[[noreturn]] void NoRenderer(){throw 1;}
struct Query {uint64_t fence=0;bool open=false;uint32_t carried=0;};
struct D3D12Backend {
  Fence fence;Device dev;Readback read{&fence};Queue queue;ID3D12CommandList command;int heap=0;Allocator allocator;
  Ptr<Fence> fence_{&fence};Ptr<Device> dev_{&dev};Ptr<Readback> query_read_{&read};Ptr<Queue> queue_{&queue};Ptr<int> query_heap_{&heap};
  struct Lane {Ptr<ID3D12CommandList> cl;} lane{{&command}};
  struct Frame {uint64_t fence=0;Ptr<Allocator> alloc;struct Garbage {void clear(){}} garbage;int texels=0;} frame{0,{&allocator},{},0};
  std::array<Query,kQueryCount> queries_{};uint32_t open_queries_=0;uint64_t fence_value_=0;bool lost_=false;
  Lane& L(){return lane;} Frame& CurrentFrame(){return frame;} void Rebind(){} void Begin(){} void RecycleLanes(){} void Recycle(int&){} void WaitFence(uint64_t value){assert(fence.completed>=value);}
  void Submit(bool);void Kick();
  bool WaitNativeFence(uint64_t);void CloseOpenQuerySegments();bool CollectOpenQuerySegments(uint64_t);void ResumeOpenQuerySegments();bool KickNative(bool);
  void BeginQuery(uint32_t);void EndQuery(uint32_t);bool WaitForEventQuery();bool QueryResult(uint32_t,uint32_t&);
};
#include "methods.inc"
int main(){
  std::mt19937 rng(6534);unsigned cases=0;
  for(unsigned i=0;i<4096;++i){
    D3D12Backend b;uint32_t result=0;
    const uint64_t a=rng(),c=rng(),d=rng();
    b.BeginQuery(0);b.command.Draw(a);b.BeginQuery(1);b.command.Draw(c);
    assert(b.WaitForEventQuery());assert(b.command.open[0]&&b.command.open[1]);assert(b.read.maps==1);
    assert(!b.QueryResult(0,result));b.command.Draw(d);b.EndQuery(0);
    assert(b.QueryResult(0,result)&&result==std::min<uint64_t>(UINT32_MAX,a+c+d));
    b.command.Draw(7);b.EndQuery(1);assert(b.QueryResult(1,result)&&result==std::min<uint64_t>(UINT32_MAX,c+d+7));
    assert(!b.open_queries_&&!b.command.open[0]&&!b.command.open[1]);
    b.BeginQuery(0);b.command.Draw(13);assert(b.WaitForEventQuery());b.BeginQuery(0);b.command.Draw(3);b.EndQuery(0);
    assert(b.QueryResult(0,result)&&result==3);
    b.BeginQuery(0);b.command.Draw(11);b.Submit(true);
    assert(b.command.open[0]&&b.queries_[0].carried==11);
    b.command.Draw(17);b.Submit(false);
    assert(b.command.closed&&!b.command.open[0]&&b.queries_[0].carried==28);
    // Present resets the next allocator/list and calls ResumeOpenQuerySegments.
    assert(b.command.Reset(&b.allocator,nullptr)==0);b.Begin();b.ResumeOpenQuerySegments();
    b.command.Draw(19);b.EndQuery(0);assert(b.QueryResult(0,result)&&result==47);++cases;
  }
  {D3D12Backend b;b.BeginQuery(0);b.queue.stall=true;ticks=0;assert(!b.WaitForEventQuery()&&b.lost_&&b.read.maps==0);++cases;}
  {D3D12Backend b;b.BeginQuery(0);b.dev.removed=true;assert(!b.WaitForEventQuery()&&b.lost_&&b.read.maps==0);++cases;}
  {D3D12Backend b;b.BeginQuery(0);b.read.fail=true;assert(!b.WaitForEventQuery()&&b.lost_&&b.read.maps==0);++cases;}
  {D3D12Backend b;b.BeginQuery(0);b.command.fail_close=true;assert(!b.WaitForEventQuery()&&b.lost_&&b.queue.submits==0);++cases;}
  {D3D12Backend b;b.BeginQuery(0);b.queue.fail=true;assert(!b.WaitForEventQuery()&&b.lost_&&b.read.maps==0);++cases;}
  {D3D12Backend b;b.BeginQuery(0);b.command.fail_reset=true;assert(!b.WaitForEventQuery()&&b.lost_);++cases;}
  std::cout<<cases<<" mocked D3D12 query submission scenarios passed\n";
}
