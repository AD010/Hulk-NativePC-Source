#include "XboxTextureCodec.h"
#include "DdsCacheFormat.h"
#include <cassert>
using namespace hulkpc;
static void BE(arc::Bytes& b,size_t at,uint32_t x){for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(x>>(24-8*i));}
int main(){
  using namespace arc;
  std::string name="building_test";Bytes b={'L','F','X','T'};
  b.insert(b.end(),name.begin(),name.end());b.push_back(0);
  size_t base=b.size(),outer=base+22,start=outer+8,n=Storage(8,8,8);
  b.resize(start+n+52);BE(b,base+1,8);BE(b,base+5,8);BE(b,base+13,1);BE(b,base+17,uint32_t(n));
  BE(b,outer,uint32_t(b.size()-outer-4));BE(b,outer+4,uint32_t(b.size()-outer-8));
  size_t d=b.size()-52;BE(b,d,3);BE(b,d+4,1);BE(b,d+20,0xffff0000);BE(b,d+24,0xffff0000);
  BE(b,d+28,0x81000002);BE(b,d+32,18);BE(b,d+36,7|(7<<13));BE(b,d+40,0xd10);BE(b,d+48,0xa00);
  for(unsigned i=0;i<4;++i)for(unsigned j=0;j<8;++j)b[start+Tile(i%2,i/2,32,8)+j]=uint8_t(i+1);
  Bytes out;assert(Decode(b,Hash(name),nullptr,out));dds::Info info;
  assert(dds::Parse(out.data(),out.size(),info)&&info.width==8&&info.height==8&&info.levels==1);
  for(unsigned i=0;i<32;++i)assert(out[128+i]==i/8+1);
  assert(!Decode(b,Hash(name)+1,nullptr,out));b.pop_back();assert(!Decode(b,Hash(name),nullptr,out));
}
