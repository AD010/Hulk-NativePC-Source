#include "../native_port/src/eor_native_wave_job.h"
#include <cstdlib>
static void Check(bool ok){if(!ok)std::abort();}
#include <thread>
using namespace hulk::eor::audio;
int main(){
  using Job=NativeWaveDecodeJob<int,int,std::shared_ptr<const int>>;
  Job job;
  auto owner=std::make_shared<const int>(7);
  std::promise<void> finish;
  auto ready=finish.get_future().share();
  Check(job.Request(owner,3,[ready](int value,int key){
    ready.wait();return std::make_shared<const int>(value+key);
  }));
  Check(!job.Poll());
  Check(!job.Request(owner,4,[](int,int){return std::shared_ptr<const int>{};}));
  auto old=owner;owner=std::make_shared<const int>(9);
  finish.set_value();
  std::optional<Job::Result> result;
  while(!(result=job.Poll()))std::this_thread::yield();
  Check(result->owner==old&&result->owner!=owner&&result->key==3&&*result->wave==10);
  Check(!job.Poll());
  Check(job.Request(owner,4,[](int,int)->std::shared_ptr<const int>{throw 1;}));
  while(!(result=job.Poll()))std::this_thread::yield();
  Check(result->owner==owner&&result->key==4&&!result->wave);
  Check(job.Request(owner,5,[](int value,int key){return std::make_shared<const int>(value+key);}));
  while(!(result=job.Poll()))std::this_thread::yield();
  Check(*result->wave==14);
}
