#include "TextureDimensionPolicy.h"
#include <cassert>
using namespace hulkpc::texturecache;
int main(){
  assert(FitsTextureDimensions(4096,2048,4096,4096,0));
  assert(!FitsTextureDimensions(4097,2048,4096,4096,0));
  assert(!FitsTextureDimensions(2048,4097,4096,4096,0));
  assert(FitsTextureDimensions(2048,1024,8192,8192,2048));
  assert(!FitsTextureDimensions(4096,1024,8192,8192,2048));
  assert(!FitsTextureDimensions(1024,4096,8192,8192,2048));
  assert(!FitsTextureDimensions(0,1024,8192,8192,0));
  assert(!FitsTextureDimensions(1024,1024,0,8192,0));
  assert(!FitsTextureDimensions(1024,1024,8192,0,0));
}
