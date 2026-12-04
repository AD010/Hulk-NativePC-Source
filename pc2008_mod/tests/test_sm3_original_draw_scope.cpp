#include "Sm3OriginalDrawScope.h"
#include <cassert>
#include <cstring>
#include <map>
using namespace hulkpc::sm3;
int main(){
    OriginalDrawContext a{0x10000,0x20000,0x30000,0x40000},b{1,2,3,4},out{};
    assert(!OriginalDrawScope::Take(0x5def78,out));
    {OriginalDrawScope s(a);assert(!OriginalDrawScope::Take(0x5def77,out));
     {OriginalDrawScope nested(b);assert(OriginalDrawScope::Take(0x5def78,out)&&out.mesh==1);assert(!OriginalDrawScope::Take(0x5def78,out));}
     assert(OriginalDrawScope::Take(0x5def78,out)&&out.mesh==a.mesh);assert(!OriginalDrawScope::Take(0x5def78,out));}
    assert(!OriginalDrawScope::Take(0x5def78,out));
    std::map<uint32_t,uint8_t> mem;
    auto put=[&](uint32_t at,uint32_t v){for(unsigned i=0;i<4;++i)mem[at+i]=uint8_t(v>>(8*i));};
    auto read=[&](uint32_t at,void* p,size_t n){auto* d=static_cast<uint8_t*>(p);for(size_t i=0;i<n;++i){auto it=mem.find(at+uint32_t(i));if(it==mem.end())return false;d[i]=it->second;}return true;};
    put(a.renderer,0x90000);put(a.mesh+0x10,18);put(a.shader+0x30,0x50000);put(a.item,0x7cc000);put(0x7cc030,0x401000);put(a.item+0x20,0x60000);
    put(0x401000,0xc320418b);put(0x401004,0);uint32_t e=0,w=0;
    assert(OriginalDrawMaterial(read,a,0x90000,6,e,w)&&e==0x50000&&w==0x60000);
    assert(!OriginalDrawMaterial(read,a,0x90001,6,e,w));assert(!OriginalDrawMaterial(read,a,0x90000,5,e,w));
    put(0x401000,0xc320418d);assert(!OriginalDrawMaterial(read,a,0x90000,6,e,w));
    put(0x401000,0x0020818b);put(0x401004,0x00c30000);assert(OriginalDrawMaterial(read,a,0x90000,6,e,w));
    put(0x7cc030,0x900000);assert(!OriginalDrawMaterial(read,a,0x90000,6,e,w));
}
