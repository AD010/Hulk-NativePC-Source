#include "../src/eor_original_pipeline_key.h"
#include "../src/eor_recent_variant_cache.h"
#include <memory>
#include <random>
#undef NDEBUG
#include <cassert>
#include <string>
#include <vector>
using namespace Diligent;
using hulk::eor::gpu::OriginalGraphicsPipelineKey;
static void CheckRecentVariants() {
  using hulk::eor::gpu::RecentVariantCache;
  struct V{int key;std::shared_ptr<int> resource;};
  RecentVariantCache<int,V> c(4096);
  for(int i=0;i<128;++i)c.Remember(1,{i,std::make_shared<int>(i)});
  for(int n=0;n<100;++n)for(int i=0;i<128;++i){
    auto* v=c.Find(1,[&](const V& v){return v.key==i;});
    assert(v && *v->resource==i);
  }
  auto hold=c.Find(1,[](const V& v){return v.key==0;})->resource;
  for(int i=0;i<4096;++i)c.Remember(2,{i,std::make_shared<int>(i)});
  assert(c.Size()==4096 && *hold==0 && !c.Find(1,[](const V&){return true;}));
  c.Clear();assert(!c.Size());
  RecentVariantCache<int,V> actual(17);
  std::list<std::pair<int,int>> expected;
  std::mt19937 rng(1234567);
  for(int i=0;i<100000;++i){
    const int g=rng()%8,k=rng()%16;
    const auto key=std::pair{g,k};
    const auto pos=std::find(expected.begin(),expected.end(),key);
    auto* v=actual.Find(g,[&](const V& v){return v.key==k;});
    assert(bool(v)==(pos!=expected.end()));
    if(v){assert(*v->resource==k);expected.erase(pos);}
    else actual.Remember(g,{k,std::make_shared<int>(k)});
    expected.push_front(key);if(expected.size()>17)expected.pop_back();
    assert(actual.Size()==expected.size());
  }
}
int main() {
  CheckRecentVariants();
  GraphicsPipelineDesc state{};
  state.NumRenderTargets=1;
  state.RTVFormats[0]=TEX_FORMAT_RGBA8_UNORM;
  state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
  state.SmplDesc.Count=4;
  state.RasterizerDesc.ScissorEnable=true;
  std::string semantic="ATTRIB";
  std::vector<LayoutElement> layout{{0,0,4,VT_FLOAT32,False,0,16},
                                    {1,1,4,VT_UINT32,False,0,16}};
  layout[0].HLSLSemantic=semantic.c_str();
  state.InputLayout={layout.data(),static_cast<Uint32>(layout.size())};
  OriginalGraphicsPipelineKey key(state);
  auto independent=layout;
  independent[0].HLSLSemantic="ATTRIB";
  auto same=state;
  same.InputLayout.LayoutElements=independent.data();
  // The key is unaffected by destroying the source layout/semantic.
  layout.clear();layout.shrink_to_fit();semantic.assign(128,'x');
  assert(key.Matches(same));
  auto changed=same;changed.SmplDesc.Count=1;assert(!key.Matches(changed));
  changed=same;changed.SampleMask=7;assert(!key.Matches(changed));
  changed=same;changed.RTVFormats[0]=TEX_FORMAT_RGBA16_FLOAT;assert(!key.Matches(changed));
  changed=same;changed.DepthStencilDesc.DepthWriteEnable=false;assert(!key.Matches(changed));
  changed=same;changed.RasterizerDesc.CullMode=CULL_MODE_NONE;assert(!key.Matches(changed));
  changed=same;changed.BlendDesc.RenderTargets[0].BlendEnable=true;assert(!key.Matches(changed));
  independent[1].ValueType=VT_FLOAT32;assert(!key.Matches(same));
  independent[1].ValueType=VT_UINT32;independent[1].Stride=32;assert(!key.Matches(same));
  independent[1].Stride=16;independent[0].HLSLSemantic="POSITION";assert(!key.Matches(same));
  independent[0].HLSLSemantic="ATTRIB";assert(key.Matches(same));
  changed=same;changed.InputLayout.NumElements=1;assert(!key.Matches(changed));
  changed=same;changed.InputLayout.LayoutElements=nullptr;assert(!key.Matches(changed));
}
