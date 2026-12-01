#include "../native_port/src/eor_native_wave_cache.h"
#include <cassert>
using namespace hulk::eor::audio;
int main() {
  NativeWaveCache cache(16,2);
  unsigned decodes=0;
  auto load=[&](){++decodes;return std::make_shared<const NativeDecodedWave>(
      NativeDecodedWave{4,48000,1,{1,2,3,4}});};
  auto a=cache.Get({1,1},load);
  auto b=cache.Get({1,2},load);
  assert(a&&b&&a!=b&&cache.Bytes()==16&&decodes==2);
  for(unsigned i=0;i<1000;++i)assert(cache.Get({1,1},load)==a);
  assert(decodes==2);
  auto c=cache.Get({2,1},load);
  assert(c&&cache.Size()==2&&cache.Bytes()==16&&decodes==3);
  assert(cache.Get({1,1},load)==a);
  assert(cache.Get({1,2},load)!=b&&decodes==4);
  assert(b->pcm[3]==4); // eviction cannot invalidate an in-flight caller
  auto failed=[]()->NativeWaveCache::Wave{return {};};
  assert(!cache.Get({7,8},failed)&&cache.Size()==2);
  auto large=[](){return std::make_shared<const NativeDecodedWave>(
      NativeDecodedWave{32,48000,1,std::vector<int16_t>(32)});};
  assert(cache.Get({9,1},large)&&cache.Size()==2&&cache.Bytes()==16);
  NativeWaveHandoff handoff;
  auto long_wave=cache.Get({9,1},large);
  handoff.Store({9,1},long_wave);
  assert(!handoff.Ready({1,1})&&!handoff.Take({1,1}));
  assert(cache.Get({1,1},load)==a); // unrelated cache hit
  assert(handoff.Ready({9,1}));
  const auto completed=handoff.Take({9,1});
  assert(completed&&*completed==long_wave&&!handoff.Ready({9,1}));
  handoff.Store({7,8},{}); // completed failure differs from no result
  assert(!handoff.Take({7,9})&&handoff.Ready({7,8}));
  const auto invalid=handoff.Take({7,8});
  assert(invalid&&!*invalid&&!handoff.Ready({7,8}));
  handoff.Store({9,1},long_wave);handoff.Clear();
  assert(!handoff.Take({9,1}));
  cache.Clear();assert(!cache.Size()&&!cache.Bytes());
  assert(cache.Get({1,1},load)!=a&&decodes==5);
}
