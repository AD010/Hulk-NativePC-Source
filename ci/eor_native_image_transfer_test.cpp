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
  for(uint32_t samples:{1u,2u,4u,8u,16u})for(bool depth:{false,true})
  for(uint32_t l=0;l<=4;++l)for(uint32_t t=0;t<=4;++t)
  for(uint32_t r=0;r<=4;++r)for(uint32_t b=0;b<=4;++b)
  for(uint32_t x=0;x<=4;++x)for(uint32_t y=0;y<=4;++y){
    const NativeTransferRegion region{{l,t,r,b},{x,y}};
    bool ok=samples!=16u && (!depth || samples==1u) && l<r && t<b;
    if(ok)for(uint32_t j=t;j<b;++j)for(uint32_t i=l;i<r;++i)
      if(i>=sw || j>=sh || x+i-l>=dw || y+j-t>=dh)ok=false;
    const auto plan=PlanNativeImageTransfer({sw,sh,samples,1},{dw,dh,1,1},region,depth);
    Check(bool(plan)==ok);++cases;
    if(!ok)continue;
    ++accepted;
    const bool whole=(r-l)*(b-t)==sw*sh && (r-l)*(b-t)==dw*dh;
    Check(plan->whole_images==whole && plan->region.source==region.source &&
          plan->region.destination==region.destination);
    Check(plan->op==(samples==1u?NativeTransferOp::Copy:NativeTransferOp::Resolve));
    Check(plan->source_image==NativeTransferImage{sw,sh,samples,1} &&
          plan->destination_image==NativeTransferImage{dw,dh,1,1} && plan->packed_depth==depth);
  }
  const NativeTransferImage screen{2560,1600,4,1},resolve{2560,1600,1,1};
  auto p=PlanNativeImageTransfer(screen,resolve,{},false);
  Check(p && p->op==NativeTransferOp::Resolve && p->whole_images);
  const NativeTransferImage screen8{2560,1600,8,1};
  p=PlanNativeImageTransfer(screen8,resolve,{},false);
  Check(p && p->op==NativeTransferOp::Resolve && p->whole_images);
  Check(!PlanNativeImageTransfer(screen8,resolve,{},true));
  Check(!PlanNativeImageTransfer(screen8,screen8,{},false));
  Check(!PlanNativeImageTransfer({2560,1600,16,1},resolve,{},false));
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
  // The same legal copy rectangle is not authorization to use a different
  // physical source/destination format, extent, or packed-depth aspect.
  const auto color_atlas=PlanNativeImageTransfer({1024,1024,1,2},{2048,2048,1,2},atlas->region,false);
  const auto larger_atlas=PlanNativeImageTransfer({1024,1024,1,2},{4096,2048,1,2},atlas->region,true);
  const auto different_format=PlanNativeImageTransfer({1024,1024,1,3},{2048,2048,1,3},atlas->region,true);
  Check(color_atlas && larger_atlas && different_format && *atlas!=*color_atlas &&
        *atlas!=*larger_atlas && *atlas!=*different_format);
  auto altered=*atlas;altered.region.destination[0]=0;
  Check(altered!=*atlas);
  altered=*atlas;altered.whole_images=true;Check(altered!=*atlas);
  altered=*atlas;altered.op=NativeTransferOp::Resolve;Check(altered!=*atlas);
  const NativeTransferRegion partial{{320,160,960,480},{1280,800}};
  const auto sub=PlanNativeImageTransfer(screen,resolve,partial,false);
  Check(sub && sub->op==NativeTransferOp::Resolve && !sub->whole_images &&
        sub->region.source==partial.source && sub->region.destination==partial.destination);
  const auto sub8=PlanNativeImageTransfer(screen8,resolve,partial,false);
  Check(sub8 && sub8->op==NativeTransferOp::Resolve && !sub8->whole_images &&
        sub8->region.source==partial.source && sub8->region.destination==partial.destination);
  std::cout<<cases<<" transfer cases, "<<accepted<<" valid regions\n";
}
