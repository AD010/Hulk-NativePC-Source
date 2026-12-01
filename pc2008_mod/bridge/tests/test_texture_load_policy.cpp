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
  assert(!HasExplicitMipSkip(Default));
  assert(!HasExplicitMipSkip(0));
  assert(!HasExplicitMipSkip(0x00600004u));
  assert(HasExplicitMipSkip(0x08000004u));
  assert(HasExplicitMipSkip(0xf8000004u));
}
