#include "../src/SamplerCapsCache.h"
#include <cassert>
struct Caps {unsigned texture=0,cube=0,volume=0,maxAF=0;};
int main() {
  hulkpc::SamplerCapsCache<Caps> a,b;
  Caps out{};
  assert(!a.CopyTo(out));
  a.Update(true,true,{1,2,4,16});
  b.Update(true,true,{4,0,2,8});
  assert(a.CopyTo(out) && out.texture==1 && out.cube==2 && out.volume==4 && out.maxAF==16);
  assert(b.CopyTo(out) && out.texture==4 && out.cube==0 && out.volume==2 && out.maxAF==8);
  a.Update(true,true,{2,4,8,4});
  assert(a.CopyTo(out) && out.maxAF==4 && out.texture==2);
  a.Update(true,false,{1,2,4,16});
  assert(!a.CopyTo(out));
  a.Update(false,true,{1,2,4,16});
  assert(!a.CopyTo(out));
  assert(b.CopyTo(out) && out.maxAF==8);
}
