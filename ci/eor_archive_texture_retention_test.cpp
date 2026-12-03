#include "../native_port/src/eor_archive_texture_retention.h"
#include <cstdlib>
#include <memory>
#include <tuple>
using Key=std::tuple<unsigned,unsigned,unsigned>;
using Cache=hulk::eor::gpu::ArchiveTextureRetention<Key,int>;
void Check(bool ok) {if(!ok)std::abort();}
int main() {
  const Key a{1,0,0},b{2,0,0},c{3,0,0},srgb{1,1,0},cube{1,0,1};
  Cache cache(8,2);
  auto first=std::make_shared<const int>(11);
  cache.Remember(a,first,4);
  cache.Remember(b,std::make_shared<const int>(22),4);
  Check(cache.Find(a)==first); // recent reuse protects A from one-off B
  cache.Remember(c,std::make_shared<const int>(33),4);
  Check(!cache.Find(b) && cache.Find(a)==first && cache.Find(c));
  Check(cache.RetainedBytes()==8 && cache.RetainedCount()==2);
  // Eviction releases only cache ownership; a material still owns A.
  cache.Remember(srgb,std::make_shared<const int>(44),4);
  cache.Remember(cube,std::make_shared<const int>(55),4);
  Check(cache.Find(a)==first);
  Check(cache.RetainedBytes()==8 && cache.RetainedCount()==2);
  Check(!cache.Find({1,2,0}));
  // Oversized images do not displace a normal working set.
  auto big=std::make_shared<const int>(99);
  const Key oversized{9,0,0};
  cache.Remember(oversized,big,16);
  Check(cache.Find(oversized)==big && cache.RetainedBytes()==8);
  big.reset();Check(!cache.Find(oversized));
  cache.Clear();Check(cache.RetainedCount()==0 && cache.RetainedBytes()==0);
  Check(!cache.Find(a) && *first==11); // explicit generation reset
  Cache disabled(8,0);
  disabled.Remember(a,first,4);
  Check(disabled.Find(a)==first && !disabled.RetainedCount());
  Cache limited(100,1);
  limited.Remember(a,first,4);
  limited.Remember(b,std::make_shared<const int>(22),4);
  Check(limited.RetainedCount()==1 && limited.Find(a)==first);
  Check(limited.RetainedCount()==1 && !limited.Find(b));
}
