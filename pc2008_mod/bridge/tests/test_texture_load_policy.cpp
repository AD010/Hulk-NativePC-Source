#include "TextureLoadPolicy.h"
#include <cassert>
using namespace hulkpc::texturecache;
int main(){
  ImageShape a{128,64,8,0x31545844}, b{512,256,10,0x31545844};
  LoadRequest out{};
  assert(AllowsSourceInfoReplacement(false,false,a,b));
  assert(AllowsSourceInfoReplacement(true,false,a,a));
  assert(!AllowsSourceInfoReplacement(true,false,a,b));
  assert(AllowsSourceInfoReplacement(true,true,a,b));
  auto extraMips=a;extraMips.levels++;
  assert(!AllowsSourceInfoReplacement(true,false,a,extraMips));
  auto differentFormat=a;differentFormat.format=0x33545844u;
  assert(!AllowsSourceInfoReplacement(true,false,a,differentFormat));
  assert(UpgradeRequest({128,64,8,a.format},a,b,out));
  assert(out.width==512 && out.height==256 && out.levels==10 && out.format==a.format);
  assert(UpgradeRequest({Default,NonPow2,FromFile,0},a,b,out));
  assert(out.width==Default && out.height==NonPow2 && out.levels==FromFile && out.format==0);
  assert(!UpgradeRequest({64,64,8,a.format},a,b,out));
  assert(!UpgradeRequest({128,64,1,a.format},a,b,out));
  assert(!UpgradeRequest({128,64,8,0x35545844},a,b,out));
  assert(!UpgradeRequest({128,64,8,a.format},a,{512,128,10,a.format},out));
  assert(!UpgradeRequest({128,64,8,a.format},a,{512,256,7,a.format},out));
  assert(!UpgradeRequest({128,64,8,a.format},a,a,out));
  assert(UpgradeRequest({128,64,8,a.format},a,a,out,true));
  assert(out.width==128 && out.height==64 && out.levels==8);
  assert(!UpgradeRequest({64,64,8,a.format},a,a,out,true));
  assert(!UpgradeRequest({128,64,1,a.format},{128,64,1,a.format},b,out));
  assert(!UpgradeRequest({128,64,NonPow2,a.format},a,b,out));
  assert(UpgradeRequest({128,64,1,a.format},{128,64,1,a.format},{512,256,1,a.format},out));
  // D3DXCreateTextureFromFileInMemoryEx takes dimensions from the file
  // for zero as well as D3DX_DEFAULT. Preserve the caller's sentinel.
  assert(UpgradeRequest({0,0,0,0},a,b,out));
  assert(out.width==0 && out.height==0 && out.levels==0 && out.format==0);
  assert(UpgradeRequest({0,64,FromFile,a.format},a,b,out));
  assert(out.width==0 && out.height==256 && out.levels==FromFile);
  // Incomplete source chains remain usable for explicit/from-file requests,
  // but not for requests that would synthesize missing mip levels.
  assert(FullMipCount(512,256)==10);
  assert(FullMipCount(9,5)==4);
  assert(FullMipCount(1,1)==1);
  assert(FullMipCount(0,1)==0);
  assert(FullMipCount(0xffffffffu,1)==32);
  assert(CanLoadAuthoredMipChain(Default,b));
  assert(CanLoadAuthoredMipChain(0,b));
  auto partial=b;partial.levels=8;
  assert(!CanLoadAuthoredMipChain(Default,partial));
  assert(!CanLoadAuthoredMipChain(0,partial));
  assert(CanLoadAuthoredMipChain(FromFile,partial));
  assert(CanLoadAuthoredMipChain(8,partial));
  assert(!CanLoadAuthoredMipChain(10,partial));
  assert(!CanLoadAuthoredMipChain(FromFile,{1,1,2,b.format}));
  assert(!CanLoadAuthoredMipChain(FromFile,{1,1,0,b.format}));
  assert(!CanLoadAuthoredMipChain(FromFile,{0,1,1,b.format}));
  assert(SupportsNativeBcShape(b,true,false,true,2));
  assert(!SupportsNativeBcShape(b,true,false,true,1));
  assert(!SupportsNativeBcShape(b,true,true,true,0));
  assert(!SupportsNativeBcShape(b,true,false,false,0));
  assert(SupportsNativeBcShape({256,256,1,b.format},true,true,false,1));
  assert(!SupportsNativeBcShape({9,5,4,b.format},true,false,true,2));
  assert(SupportsNativeBcShape({9,5,4,b.format},false,false,true,2));
  assert(!SupportsNativeBcShape({5,9,4,b.format},false,false,true,1));
  assert(SupportsNativeBcShape({0xffffffffu,0xffffffffu,1,b.format},false,true,true,0xffffffffu));
  assert(!SupportsNativeBcShape({0,1,1,b.format},false,false,true,0));
  assert(!HasExplicitMipSkip(Default));
  assert(!HasExplicitMipSkip(0));
  assert(!HasExplicitMipSkip(0x00600004u));
  assert(HasExplicitMipSkip(0x08000004u));
  assert(HasExplicitMipSkip(0xf8000004u));
}
