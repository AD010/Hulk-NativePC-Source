#include "ShaderContract.h"
#include <cassert>
using namespace hulkpc::shadercache;
int main(){
  std::vector<uint32_t> a{0xffff0300,0x0008fffe,0x42415443,28,0,0,0,0,0,0,0x0200001f,0x80000000,0x900f0000,0x02000001,0x800f0000,0x90e40000,0xffff};
  auto b=a;b[14]^=1;
  assert(Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[12]^=1;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[4]^=1;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[0]=0xffff0200;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[1]=0x7ffffffe;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  assert(!Compatible(a.data(),a.size(),a.data(),a.size()-1));
  b=a;b.push_back(0);assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
}
