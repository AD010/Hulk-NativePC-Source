#pragma once
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace hulk::eor::gpu {
// Engine-owned, single-pass spatial AA at the final native pixel lattice.
// No Xbox shader, sample pattern, motion vectors or upscale. Five exact
// texel reads with clamped coordinates. A local luma second derivative
// selects the smoothing direction and suppresses constant/linear regions.
// The center alpha is preserved. This is not FXAA/SMAA/TAA or DLSS.
inline std::vector<uint32_t> BuildNativeSpatialAaSpirv() {
  std::vector<uint32_t> w{0x07230203u,0x00010000u,0u,0u,0u};
  uint32_t next=1;
  const auto id=[&] {return next++;};
  const auto emit=[&](uint32_t op,std::initializer_list<uint32_t> a) {
    w.push_back((uint32_t(a.size()+1u)<<16u)|op);w.insert(w.end(),a.begin(),a.end());
  };
  const auto result=[&](uint32_t op,uint32_t type,std::initializer_list<uint32_t> a) {
    const auto n=id();w.push_back((uint32_t(a.size()+3u)<<16u)|op);
    w.push_back(type);w.push_back(n);w.insert(w.end(),a.begin(),a.end());return n;
  };
  const auto main=id(),ext=id(),v=id(),f=id(),f2=id(),f3=id(),f4=id(),i=id(),i2=id();
  const auto image=id(),image_ptr=id(),input_ptr=id(),output_ptr=id(),fn=id();
  const auto source=id(),frag=id(),out=id();
  emit(17,{1});emit(17,{50}); // Shader, ImageQuery
  emit(11,{ext,0x4c534c47u,0x6474732eu,0x3035342eu,0u}); // GLSL.std.450
  emit(14,{0,1});emit(15,{4,main,0x6e69616du,0,frag,out});emit(16,{main,7});
  emit(3,{2,450});emit(5,{source,0x72756f53u,0x00006563u}); // Source
  emit(71,{source,34,0});emit(71,{source,33,0});
  emit(71,{frag,11,15});emit(71,{out,30,0});
  emit(19,{v});emit(22,{f,32});emit(23,{f2,f,2});emit(23,{f3,f,3});emit(23,{f4,f,4});
  emit(21,{i,32,1});emit(23,{i2,i,2});emit(25,{image,f,1,0,0,0,1,0});
  emit(32,{image_ptr,0,image});emit(32,{input_ptr,1,f4});emit(32,{output_ptr,3,f4});
  emit(33,{fn,v});
  const auto ic=[&](int32_t n){return result(43,i,{uint32_t(n)});};
  const auto fc=[&](float n){return result(43,f,{std::bit_cast<uint32_t>(n)});};
  const auto zero=ic(0),one=ic(1),minus=ic(-1);
  const auto z2=result(44,i2,{zero,zero}),o2=result(44,i2,{one,one});
  const auto left=result(44,i2,{minus,zero}),right=result(44,i2,{one,zero});
  const auto up=result(44,i2,{zero,minus}),down=result(44,i2,{zero,one});
  const auto fzero=fc(0.f),fone=fc(1.f),two=fc(2.f),half=fc(.5f);
  const auto threshold=fc(.0625f),relative=fc(.125f),eps=fc(.000001f);
  const auto lr=fc(.2126f),lg=fc(.7152f),lb=fc(.0722f);
  const auto luma_weights=result(44,f3,{lr,lg,lb});
  emit(59,{image_ptr,source,0});emit(59,{input_ptr,frag,1});emit(59,{output_ptr,out,3});
  emit(54,{v,main,0,fn});emit(248,{id()});
  const auto p4=result(61,f4,{frag}),p2=result(79,f2,{p4,p4,0,1});
  const auto p=result(110,i2,{p2}),tex=result(61,image,{source});
  const auto size=result(103,i2,{tex,zero}),last=result(130,i2,{size,o2});
  const auto fetch=[&](uint32_t coord) {
    const auto clamped=result(12,i2,{ext,45,coord,z2,last}); // SClamp
    return result(95,f4,{tex,clamped,2,zero}); // Lod=0
  };
  const auto c=fetch(p),l=fetch(result(128,i2,{p,left})),r=fetch(result(128,i2,{p,right}));
  const auto u=fetch(result(128,i2,{p,up})),d=fetch(result(128,i2,{p,down}));
  const auto lum=[&](uint32_t color) {
    const auto rgb=result(79,f3,{color,color,0,1,2});return result(148,f,{rgb,luma_weights});
  };
  const auto lc=lum(c),ll=lum(l),lr_=lum(r),lu=lum(u),ld=lum(d);
  const auto add=[&](uint32_t a,uint32_t b){return result(129,f,{a,b});};
  const auto sub=[&](uint32_t a,uint32_t b){return result(131,f,{a,b});};
  const auto mul=[&](uint32_t a,uint32_t b){return result(133,f,{a,b});};
  const auto div=[&](uint32_t a,uint32_t b){return result(136,f,{a,b});};
  const auto max=[&](uint32_t a,uint32_t b){return result(12,f,{ext,40,a,b});};
  const auto abs=[&](uint32_t a){return result(12,f,{ext,4,a});};
  const auto scale=[&](uint32_t color,uint32_t scalar){return result(142,f4,{color,scalar});};
  const auto sum=[&](uint32_t a,uint32_t b){return result(129,f4,{a,b});};
  const auto twice=mul(lc,two);
  const auto hx=abs(sub(twice,add(ll,lr_))),hy=abs(sub(twice,add(lu,ld)));
  const auto curv=max(hx,hy);
  const auto peak_x=max(ll,lr_),peak_y=max(lu,ld);
  const auto peak=max(lc,max(peak_x,peak_y));
  const auto gate=max(threshold,mul(relative,peak));
  const auto above=sub(curv,gate),denom=max(curv,eps);
  const auto strength=mul(half,result(12,f,{ext,43,div(above,denom),fzero,fone}));
  const auto wx=div(hx,max(add(hx,hy),eps)),wy=sub(fone,wx);
  const auto sum_x=sum(l,r),sum_y=sum(u,d);
  const auto weight_x=mul(half,wx),weight_y=mul(half,wy);
  const auto nx=scale(sum_x,weight_x),ny=scale(sum_y,weight_y);
  const auto neighbor=sum(nx,ny);
  const auto center=scale(c,sub(fone,strength)),edge=scale(neighbor,strength);
  const auto color=sum(center,edge);
  const auto rgba=result(79,f4,{color,c,0,1,2,7}); // center alpha
  emit(62,{out,rgba});emit(253,{});emit(56,{});w[3]=next;return w;
}
} // namespace hulk::eor::gpu
