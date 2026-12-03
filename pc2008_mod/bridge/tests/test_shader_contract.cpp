#include "ShaderContract.h"
#include <cassert>
using namespace hulkpc::shadercache;
static std::vector<uint32_t> Leaf(uint32_t creator,uint32_t reg=3,uint16_t cols=4) {
  std::vector<uint32_t> ctab(25);
  auto p=reinterpret_cast<uint8_t*>(ctab.data());
  auto w=[&](unsigned at,uint32_t v){for(unsigned i=0;i<4;++i)p[at+i]=uint8_t(v>>(8*i));};
  auto h=[&](unsigned at,uint16_t v){p[at]=uint8_t(v);p[at+1]=uint8_t(v>>8);};
  w(0,28);w(4,76);w(8,0xffff0200);w(12,1);w(16,28);w(24,80);
  w(28,64);h(32,2);h(34,uint16_t(reg));h(36,1);w(40,48);
  h(48,cols==1?0:1);h(50,3);h(52,1);h(54,cols);h(56,1);
  w(64,0x746e6954);w(76,creator);
  std::vector<uint32_t> code{0xffff0200,0x001afffe,0x42415443};
  code.insert(code.end(),ctab.begin(),ctab.end());
  code.insert(code.end(),{0x02000001,0x800f0000,0xa0e40003,0xffff});
  return code;
}
int main(){
  auto old=Leaf(0x00646c6f),fresh=Leaf(0x0077656e);
  std::vector<uint32_t> normalized;
  assert(NormalizeCompiled(old,fresh,normalized));
  assert(Compatible(old.data(),old.size(),normalized.data(),normalized.size()));
  assert(normalized==old);
  // The original compiler's reserved flags can differ from FXC's. The
  // register count remains the lower WORD; original CTAB must be retained.
  auto legacy=old;legacy[3+36/4]|=0x002e0000u;
  auto modern=fresh;modern[3+36/4]|=0x00020000u;
  const char* why=nullptr;
  assert(NormalizeCompiled(legacy,modern,normalized,&why) && !why);
  assert(normalized==legacy);
  auto wrongRegister=Leaf(0x0077656e,4);
  wrongRegister[3+36/4]|=0x00020000u;
  assert(!NormalizeCompiled(legacy,wrongRegister,normalized,&why));
  assert(std::string(why)=="constant register/type/name mismatch");
  assert(normalized==legacy);
  assert(!NormalizeCompiled(old,Leaf(0x0077656e,4),normalized));
  for(uint16_t cols:{uint16_t(1),uint16_t(2),uint16_t(3)}) {
    auto a=Leaf(0x00646c6f,3,cols),b=Leaf(0x0077656e,3,cols);
    assert(NormalizeCompiled(a,b,normalized));
    assert(normalized==a);
    assert(!NormalizeCompiled(a,Leaf(0x0077656e,3,4),normalized));
  }
  fresh[0]=0xffff0300;
  assert(!NormalizeCompiled(old,fresh,normalized));
  std::vector<uint32_t> a{0xffff0300,0x0008fffe,0x42415443,28,0,0,0,0,0,0,0x0200001f,0x80000000,0x900f0000,0x02000001,0x800f0000,0x90e40000,0xffff};
  auto b=a;b[14]^=1;
  assert(Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[12]^=1;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[4]^=1;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[0]=0xffff0200;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[1]=0x7ffffffe;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  assert(!Compatible(a.data(),a.size(),a.data(),a.size()-1));
  b=a;b.push_back(0);assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  // Native VS can use the same strict bytecode/CTAB contract, but not PS.
  a[0]=0xfffe0300u;b=a;b[14]^=1;
  assert(Compatible(a.data(),a.size(),b.data(),b.size()));
  b[0]=0xffff0300u;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[0]=0xfffe0200u;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
  b=a;b[12]^=1;assert(!Compatible(a.data(),a.size(),b.data(),b.size()));
}
