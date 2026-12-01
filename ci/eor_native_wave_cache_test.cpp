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
  // Two completed distinct cues can arrive before either is consumed.
  handoff.Store({9,1},long_wave);
  handoff.Store({7,8},{});
  assert(handoff.Ready({9,1})&&handoff.Ready({7,8}));
  assert(handoff.Take({9,1})==long_wave);
  assert(handoff.Take({7,8}).has_value());
  NativeWaveHandoff bounded(36);
  bounded.Store({9,1},long_wave);
  bounded.Store({1,1},a);
  assert(bounded.Ready({9,1})&&bounded.Ready({1,1}));
  bounded.Store({1,2},b);
  assert(!bounded.Ready({9,1})&&bounded.Ready({1,1})&&bounded.Ready({1,2}));
  bounded.Store({1,1},c);
  assert(bounded.Take({1,1})==c);
  bounded.Clear();
  for(uint32_t key=1;key<=5;++key)bounded.Store({key,0},{});
  assert(!bounded.Ready({1,0})&&bounded.Ready({2,0})&&bounded.Ready({5,0}));
  bounded.Clear();
  assert(!bounded.Ready({5,0}));
  cache.Clear();assert(!cache.Size()&&!cache.Bytes());
  assert(cache.Get({1,1},load)!=a&&decodes==5);
}
