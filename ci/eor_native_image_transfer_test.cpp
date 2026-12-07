#include "../native_port/src/eor_native_image_transfer.h"
#include <cstdlib>
#include <iostream>
using namespace hulk::eor::gpu;
static void Check(bool v){if(!v)std::abort();}
int main(){
  uint64_t cases=0,accepted=0;
  // Independent exhaustive pixel-grid oracle. Includes invalid, empty,
  // reversed and out-of-range rectangles; atlas and ordinary image copies.
  for(uint32_t sw=1;sw<=3;++sw)for(uint32_t sh=1;sh<=3;++sh)
  for(uint32_t dw=1;dw<=3;++dw)for(uint32_t dh=1;dh<=3;++dh)
  for(uint32_t samples:{1u,2u,4u,8u})for(bool depth:{false,true})
  for(bool scratch:{false,true})
  for(uint32_t l=0;l<=4;++l)for(uint32_t t=0;t<=4;++t)
  for(uint32_t r=0;r<=4;++r)for(uint32_t b=0;b<=4;++b)
  for(uint32_t x=0;x<=4;++x)for(uint32_t y=0;y<=4;++y){
    const NativeTransferRegion region{{l,t,r,b},{x,y}};
    bool ok=samples!=8u && (!depth || samples==1u) && l<r && t<b;
    if(ok)for(uint32_t j=t;j<b;++j)for(uint32_t i=l;i<r;++i)
      if(i>=sw || j>=sh || x+i-l>=dw || y+j-t>=dh)ok=false;
    const auto plan=PlanNativeImageTransfer({sw,sh,samples,1},{dw,dh,1,1},region,depth,scratch);
    Check(bool(plan)==ok);++cases;
    if(!ok)continue;
    ++accepted;
    const bool whole=(r-l)*(b-t)==sw*sh && (r-l)*(b-t)==dw*dh;
    Check(plan->whole_images==whole && plan->region.source==region.source &&
          plan->region.destination==region.destination);
    Check(plan->Copies()==(samples==1u || !whole));
    Check(plan->UsesScratch()==(samples>1u && !whole));
    Check(plan->Resolves()==(samples>1u && (whole || !scratch)));
  }
  const NativeTransferImage screen{2560,1600,4,1},resolve{2560,1600,1,1};
  auto p=PlanNativeImageTransfer(screen,resolve,{},false,true);
  Check(p && p->op==NativeTransferOp::Resolve);
  Check(NativeTransferScratchMatches(screen,resolve));
  Check(!NativeTransferScratchMatches(screen,{1280,800,1,1}));
  Check(!NativeTransferScratchMatches(screen,{2560,1600,1,2}));
  Check(!NativeTransferScratchMatches(screen,screen));
  Check(!PlanNativeImageTransfer(screen,{1280,800,1,1},{},false));
  Check(!PlanNativeImageTransfer(screen,{2560,1600,1,2},{},false));
  Check(!PlanNativeImageTransfer(screen,screen,{},false));
  Check(!PlanNativeImageTransfer(screen,resolve,{},true));
  Check(!PlanNativeImageTransfer({0,1600,1,1},resolve,{},false));
  Check(!PlanNativeImageTransfer({UINT32_MAX,1600,1,1},resolve,{},false));
  Check(!MakeNativeTransferRegion({-1,0,1,1},{0,0}));
  Check(!MakeNativeTransferRegion({0,0,1,1},{0,-1}));
  const auto overflow=NativeTransferRegion{{0,0,2560,1600},{UINT32_MAX,0}};
  Check(!PlanNativeImageTransfer(resolve,resolve,overflow,false));
  const auto atlas=PlanNativeImageTransfer({1024,1024,1,2},{2048,2048,1,2},
      NativeTransferRegion{{0,0,1024,1024},{1024,0}},true);
  Check(atlas && atlas->op==NativeTransferOp::Copy && !atlas->whole_images);
  std::cout<<cases<<" transfer cases, "<<accepted<<" valid regions\n";
}
