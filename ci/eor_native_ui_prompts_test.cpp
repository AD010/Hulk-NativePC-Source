#include "../native_port/src/eor_native_ui_prompts.h"
#include "../native_port/src/eor_original_sampler_mips.h"
#include "../native_port/src/eor_pc_prompt_bank.h"
#include <cstdlib>
using namespace hulk::eor::ui;
static void Check(bool v){if(!v)std::abort();}
int main(){
  Check(PcPromptBinding(0x16FEB6A7u)=="hulk_bind_confirm");
  Check(PcPromptBinding(0x044B1949u)=="hulk_bind_back");
  Check(PcPromptBinding(0x3BEFAEB2u)=="hulk_bind_primary");
  Check(PcPromptBinding(0x8353C9D7u)=="hulk_bind_secondary");
  Check(PcPromptBinding(0xD9E8AD12u)=="hulk_bind_lt");
  Check(PcPromptBinding(0x063884F1u)=="hulk_bind_rt");
  Check(PcPromptBinding(0xAC9AA551u)=="hulk_bind_lb");
  Check(PcPromptBinding(0x734A8CB2u)=="hulk_bind_rb");
  Check(PcPromptBinding(0xB3951152u)=="hulk_bind_start");
  Check(PcPromptBinding(0xEC6B934Cu)=="hulk_bind_select");
  Check(PcPromptBinding(0xC76C7AB4u)=="hulk_bind_menu_up");
  Check(PcPromptBinding(0x9E32DFE1u)=="hulk_bind_menu_down");
  Check(PcPromptBinding(0x6E62BB29u)=="hulk_bind_menu_left");
  Check(PcPromptBinding(0xEBDDBBC2u)=="hulk_bind_menu_right");
  Check(DefaultPcPromptBinding("hulk_bind_confirm")=="Space");
  Check(DefaultPcPromptBinding("hulk_bind_back")=="F");
  Check(DefaultPcPromptBinding("hulk_bind_primary")=="MouseLeft");
  Check(DefaultPcPromptBinding("hulk_bind_secondary")=="MouseRight");
  Check(DefaultPcPromptBinding("hulk_bind_lt")=="Shift");
  Check(DefaultPcPromptBinding("hulk_bind_rt")=="Ctrl");
  Check(DefaultPcPromptBinding("hulk_bind_lb")=="Q");
  Check(DefaultPcPromptBinding("hulk_bind_rb")=="R");
  Check(DefaultPcPromptBinding("hulk_bind_start")=="Enter");
  Check(DefaultPcPromptBinding("hulk_bind_select")=="Tab");
  Check(DefaultPcPromptBinding("hulk_bind_menu_up")=="Up");
  Check(DefaultPcPromptBinding("hulk_bind_menu_down")=="Down");
  Check(DefaultPcPromptBinding("hulk_bind_menu_left")=="Left");
  Check(DefaultPcPromptBinding("hulk_bind_menu_right")=="Right");
  Check(DefaultPcPromptBinding("hulk_bind_forward")=="W");
  Check(DefaultPcPromptBinding("hulk_bind_left")=="A");
  Check(DefaultPcPromptBinding("hulk_bind_backward")=="S");
  Check(DefaultPcPromptBinding("hulk_bind_right")=="D");
  Check(DefaultPcPromptBinding("hulk_bind_unknown").empty());
  Check(PcPromptBinding(0).empty());
  Check(PcPromptBinding(kDirectionalPromptHash).empty()); // composite is not a single key
  // Resource ownership, not the viewport's camera classification, proves
  // replacement eligibility for both direct and offscreen original UI.
  hulk::eor::gpu::VerifiedEorSampler sampler{};
  sampler.original_texture_hash=0x044B1949u;
  sampler.original_fetch_register=2u;
  sampler.stage=hulk::eor::gpu::OriginalSamplerStage::Pixel;
  sampler.original_material_ownership_verified=true;
  sampler.original_shader_fetch_slot_verified=true;
  sampler.original_texture_format_and_mips_verified=true;
  Check(PcPromptBindingForVerifiedTexture(sampler,0x044B1949u)=="hulk_bind_back");
  Check(PcPromptBindingForVerifiedTexture(sampler,0x16FEB6A7u).empty());
  auto invalid=sampler;
  invalid.original_material_ownership_verified=false;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x044B1949u).empty());
  invalid=sampler;invalid.original_shader_fetch_slot_verified=false;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x044B1949u).empty());
  invalid=sampler;invalid.original_texture_format_and_mips_verified=false;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x044B1949u).empty());
  invalid=sampler;invalid.original_resolved_guest_object=1;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x044B1949u).empty());
  invalid=sampler;invalid.original_fetch_register=16;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x044B1949u).empty());
  invalid=sampler;invalid.stage=hulk::eor::gpu::OriginalSamplerStage::Vertex;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x044B1949u).empty());
  invalid=sampler;invalid.original_texture_hash=0x12345678u;
  Check(PcPromptBindingForVerifiedTexture(invalid,0x12345678u).empty());
  invalid=sampler;invalid.original_runtime_texture_guest_object=4;
  Check(!IsVerifiedPcPromptTexture(invalid,0x044B1949u));
  PcPromptBindings pc;
  constexpr std::array<uint32_t,14> hashes{
      0x16FEB6A7u,0x044B1949u,0x3BEFAEB2u,0x8353C9D7u,0xD9E8AD12u,0x063884F1u,
      0xAC9AA551u,0x734A8CB2u,0xB3951152u,0xEC6B934Cu,0xC76C7AB4u,0x9E32DFE1u,
      0x6E62BB29u,0xEBDDBBC2u};
  for(auto token:hulk::options::kBindingTokens) {
    pc.clear();
    for(auto hash:hashes)pc.emplace(std::string(PcPromptBinding(hash)),std::string(token));
    for(auto hash:hashes) {
      auto source=sampler;source.original_texture_hash=hash;
      const auto selection=ResolvePcPrompt(source,hash,pc);
      Check(selection && !selection->directional && selection->token==token &&
            selection->Identity()==token && selection->asset==KnownPcPromptAsset(token));
      source.original_runtime_texture_guest_object=4u;
      Check(!ResolvePcPrompt(source,hash,pc));
      source.original_runtime_texture_guest_object=0;
      Check(!ResolvePcPrompt(source,0u,pc));
    }
  }
  pc.clear();
  const std::array<uint32_t,4> mash_hashes{0x1f3a12c6u,0x36f2a634u,0x24662286u,0x8a0eb317u};
  const std::array<std::string_view,4> mash_tokens{"Space","F","MouseLeft","MouseRight"};
  for(size_t i=0;i<mash_hashes.size();++i) {
    pc.emplace(std::string(PcMashPromptBinding(mash_hashes[i])),std::string(mash_tokens[i]));
    auto src=sampler;src.original_texture_hash=mash_hashes[i];
    auto selected=ResolvePcPrompt(src,mash_hashes[i],pc);
    Check(selected && selected->mash && selected->token==mash_tokens[i] &&
          selected->asset==KnownPcMashPromptAsset(mash_tokens[i]) &&
          selected->Identity()==std::string("Mash:")+std::string(mash_tokens[i]));
    src.original_material_ownership_verified=false;
    Check(!ResolvePcPrompt(src,mash_hashes[i],pc));
  }
  auto ring=sampler;ring.original_texture_hash=0x88e94895u;
  Check(!ResolvePcPrompt(ring,0x88e94895u,pc));
  for(uint32_t width:{64u,128u}) {
    std::vector<uint8_t> original(size_t(width)*32u*4u);
    for(uint32_t y=0;y<32u;++y)for(uint32_t x=0;x<width;++x) {
      const size_t at=(size_t(y)*width+x)*4u;
      original[at]=x<width/2u?20u:230u;original[at+3]=255u;
    }
    const auto atlas=FitPcMashPromptImage(original,width,32u,true);
    Check(atlas.size()==256u*64u*4u);
    for(uint32_t frame=0;frame<4u;++frame) {
      const auto center=(32u*256u+frame*64u+32u)*4u;
      Check(atlas[center]==(frame<2u?20u:230u) && atlas[center+3u]==255u);
    }
  }
  Check(FitPcMashPromptImage(std::vector<uint8_t>(32u*32u*4u),32u,32u,true).empty());
  const auto static_atlas=FitPcMashPromptImage(std::vector<uint8_t>(16u*16u*4u,255),16u,16u,false);
  Check(static_atlas.size()==256u*64u*4u && static_atlas.back()==255u);
  pc.clear();
  for(size_t i=0;i<kDirectionalPromptBindings.size();++i)
    pc.emplace(std::string(kDirectionalPromptBindings[i]),std::string(std::array<std::string_view,4>{"W","A","S","D"}[i]));
  auto dpad=sampler;dpad.original_texture_hash=kDirectionalPromptHash;
  auto selected=ResolvePcPrompt(dpad,kDirectionalPromptHash,pc);
  Check(selected && selected->directional && selected->Identity()=="W|A|S|D" &&
        selected->asset=="ui_key_wasd_da");
  // Original analog art is distinct from the D-pad. Rebinding movement
  // must not change the menu arrows, and vice versa.
  for(size_t i=0;i<kMovementPromptBindings.size();++i)
    pc.emplace(std::string(kMovementPromptBindings[i]),std::string(std::array<std::string_view,4>{"I","J","K","L"}[i]));
  auto left=sampler;left.original_texture_hash=kLeftAnalogPromptHash;
  auto right=sampler;right.original_texture_hash=kRightAnalogPromptHash;
  auto ls=ResolvePcPrompt(left,kLeftAnalogPromptHash,pc);
  auto rs=ResolvePcPrompt(right,kRightAnalogPromptHash,pc);
  Check(ls && ls->directional && !ls->mouse_motion && ls->Identity()=="I|J|K|L" && ls->asset.empty());
  Check(rs && !rs->directional && rs->mouse_motion && rs->Identity()=="MouseMotion" && rs->asset=="ui_mouse_da");
  Check(IsVerifiedPcDirectionalPrompt(left,kLeftAnalogPromptHash));
  Check(!IsVerifiedPcDirectionalPrompt(right,kRightAnalogPromptHash));
  right.original_material_ownership_verified=false;
  Check(!ResolvePcPrompt(right,kRightAnalogPromptHash,pc));
  pc.erase(std::string(kMovementPromptBindings[0]));
  Check(!ResolvePcPrompt(left,kLeftAnalogPromptHash,pc));
  Check(ResolvePcPrompt(dpad,kDirectionalPromptHash,pc).has_value());
  pc.erase(std::string(kDirectionalPromptBindings[0]));
  Check(!ResolvePcPrompt(dpad,kDirectionalPromptHash,pc));
  pc.emplace(std::string(kDirectionalPromptBindings[0]),"not-a-key");
  Check(!ResolvePcPrompt(dpad,kDirectionalPromptHash,pc));
  auto directional=sampler;
  directional.original_texture_hash=kDirectionalPromptHash;
  Check(IsVerifiedPcDirectionalPrompt(directional,kDirectionalPromptHash));
  Check(!IsVerifiedPcDirectionalPrompt(directional,0x044B1949u));
  directional.original_shader_fetch_slot_verified=false;
  Check(!IsVerifiedPcDirectionalPrompt(directional,kDirectionalPromptHash));
  const std::array<std::string_view,4> arrows{"Up","Left","Down","Right"};
  const std::array<std::string_view,4> wasd{"W","A","S","D"};
  const std::array<std::string_view,4> invalid_keys{"Up","Left","","Right"};
  Check(DirectionalPromptCacheKey(arrows)=="Up|Left|Down|Right");
  Check(DirectionalPromptCacheKey(wasd)=="W|A|S|D");
  Check(DirectionalPromptCacheKey(invalid_keys).empty());
  Check(KnownPcDirectionalPromptAsset(wasd)=="ui_key_wasd_da");
  Check(KnownPcDirectionalPromptAsset(arrows)=="ui_key_cursorkeys_da");
  Check(KnownPcDirectionalPromptAsset({"Up","Right","Down","Left"}).empty());
  Check(KnownPcDirectionalPromptAsset(invalid_keys).empty());
  Check(KnownPcDirectionalPromptAsset({"W","D","S","A"}).empty());
  for(const auto size:std::array<std::array<uint32_t,2>,5>{{{16,16},{32,32},{64,32},{64,64},{128,64}}}) {
    const auto w=size[0],h=size[1];
    const auto image=RasterPcDirectionalKeycaps(arrows,w,h);
    const auto custom=RasterPcDirectionalKeycaps(wasd,w,h);
    Check(image.size()==size_t(w)*h*4u && custom.size()==image.size());
    Check(image!=custom && image[3]==0);
    const auto tw=w/3u,th=h/2u;
    const auto x0=(w-3u*tw)/2u,y0=(h-2u*th)/2u;
    for(uint32_t i=0;i<4u;++i) {
      bool ink=false;
      const auto x=x0+(i==0u?tw:(i-1u)*tw),y=y0+(i==0u?0u:th);
      for(uint32_t row=0;row<th;++row)for(uint32_t col=0;col<tw;++col)
        ink=ink || image[(size_t(y+row)*w+x+col)*4u+3u]!=0;
      Check(ink);
    }
  }
  Check(RasterPcDirectionalKeycaps(invalid_keys,64,64).empty());
  const std::vector<uint8_t> black_white{0,0,0,255,255,255,255,255};
  const auto gamma=BuildPcPromptMips(black_white,2,1,2,true);
  const auto linear=BuildPcPromptMips(black_white,2,1,2);
  Check(gamma.size()==2 && gamma[1].rgba==std::vector<uint8_t>({188,188,188,255}));
  Check(linear.size()==2 && linear[1].rgba==std::vector<uint8_t>({128,128,128,255}));
  const auto fit_gamma=FitPcPromptImage(black_white,2,1,1,1,true);
  Check(fit_gamma==gamma[1].rgba);
  const auto transparent=BuildPcPromptMips({255,0,0,0,0,255,0,255},2,1,2,true);
  Check(transparent.size()==2 && transparent[1].rgba==std::vector<uint8_t>({0,255,0,128}));
  std::vector<uint8_t> center(5u*4u,0);
  center[8]=255;center[11]=255;
  const auto odd_mips=BuildPcPromptMips(center,5,1,2);
  Check(odd_mips.size()==2 && odd_mips[1].rgba==std::vector<uint8_t>({255,0,0,51,255,0,0,51}));
  Check(RasterPcDirectionalKeycaps(arrows,8,16).empty());
  Check(!PcPromptInputActive());
  for(unsigned i=0;i<1000;++i) {
    PublishPcPromptInput(true);Check(PcPromptInputActive());
    PublishPcPromptInput(false);Check(!PcPromptInputActive());
  }
  Check(FirstPromptToken("bad, Space, Enter")=="Space");
  Check(PromptLabel("MouseLeft")=="LMB");
  Check(PromptLabel("Space")=="SPACE");
  Check(KnownPcPromptAsset("Space")=="ui_key_space_da");
  Check(KnownPcPromptAsset("MouseLeft")=="ui_mouse_leftbutton_da");
  Check(KnownPcPromptAsset("MouseRight")=="ui_mouse_rightbutton_da");
  Check(KnownPcPromptAsset("MouseMiddle")=="ui_mouse_middlebutton_da");
  Check(KnownPcPromptAsset("Enter")=="ui_key_enter_da");
  Check(KnownPcPromptAsset("Tab")=="ui_key_tab_da");
  Check(KnownPcPromptAsset("Esc")=="ui_key_escape_da");
  Check(KnownPcPromptAsset("Ctrl")=="ui_key_leftcontrol_da");
  Check(KnownPcPromptAsset("Shift")=="ui_key_leftshift_da");
  // Synthetic record payloads, never private artwork in the source tests.
  std::vector<uint8_t> bank{'H','E','O','R','P','C','U','1'};
  auto word=[&](uint32_t v){
    for(unsigned shift=0;shift<32;shift+=8)bank.push_back(static_cast<uint8_t>(v>>shift));
  };
  word(static_cast<uint32_t>(kPcPromptBankRecords.size()));
  for(const auto& rec:kPcPromptBankRecords){
    word(rec.hash);word(rec.width);word(rec.height);
    const auto size=rec.width*rec.height*4u;
    word(size);bank.resize(bank.size()+size,0x3fu);
  }
  auto images=DecodePcPromptBank(bank);
  Check(images.size()==24u && images.at(0xd813ea9au).width==128u);
  for(size_t pos:{0u,8u,12u,16u,20u,24u}){
    auto bad=bank;bad[pos]^=1u;bool rejected=false;
    try{(void)DecodePcPromptBank(bad);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected);
  }
  bank.pop_back();bool rejected=false;
  try{(void)DecodePcPromptBank(bank);}catch(const std::invalid_argument&){rejected=true;}
  Check(rejected);
  Check(KnownPcPromptAsset("F")=="ui_key_f_da");
  Check(KnownPcPromptAsset("M")=="ui_key_m_da");
  Check(KnownPcPromptAsset("1")=="ui_key_1_da");
  Check(KnownPcPromptAsset("2")=="ui_key_2_da");
  Check(KnownPcPromptAsset("3")=="ui_key_3_da");
  Check(KnownPcPromptAsset("4")=="ui_key_4_da");
  Check(KnownPcPromptAsset("Q").empty());
  for(auto key:hulk::options::kBindingTokens){
    auto image=RasterPcKeycap(key,64,64);
    Check(image.size()==64u*64u*4u);
    Check(image[3]==0);
    bool ink=false;
    for(size_t i=0;i<image.size();i+=4)if(image[i]==245 && image[i+3]==255)ink=true;
    Check(ink);
    Check(image!=RasterPcKeycap("?",64,64));
  }
  for(uint32_t w:{16u,20u,24u,28u,32u,64u})
    for(auto key:hulk::options::kBindingTokens) {
      const auto pixels=RasterPcKeycap(key,w,16u);
      Check(pixels.size()==size_t(w)*16u*4u);
      Check(pixels[3]==0);
      bool ink=false;
      for(size_t i=0;i<pixels.size();i+=4)
        if(pixels[i]==245u && pixels[i+3]==255u)ink=true;
      Check(ink);
    }
  Check(RasterPcKeycap("Q",1,1).empty());
  Check(RasterPcKeycap("Unknown",64,64).empty());
  std::vector<uint8_t> source(8u*4u*4u,255);
  auto fit=FitPcPromptImage(source,8,4,64,64);
  Check(fit.size()==64u*64u*4u && fit[3]==0);
  Check(fit[(16u*64u)*4u+3u]==255);
  Check(fit[(48u*64u)*4u+3u]==0);
  Check(FitPcPromptImage(source,4,4,64,64).empty());
  // The authentic PC Space art is 128x32. In a 32x32 A slot the old
  // uniform fit made it only eight rows high. The compact native key
  // remains in the same 32x32 slot, with opaque keyboard ink, not an
  // enlarged or distorted copy of the original art.
  const std::vector<uint8_t> wide_space(128u*32u*4u,255u);
  for(uint32_t size:{16u,32u,64u}) {
    const auto strip=FitPcPromptImage(wide_space,128,32,size,size);
    const auto compact=FitPcSingleKeyPromptImage(wide_space,128,32,size,size,"Space");
    Check(compact==RasterPcKeycap("Space",size,size));
    Check(compact.size()==strip.size() && compact!=strip);
    const auto height=[&](const std::vector<uint8_t>& image) {
      uint32_t rows=0;
      for(uint32_t y=0;y<size;++y) {
        bool opaque=false;
        for(uint32_t x=0;x<size;++x)opaque|=image[(size_t(y)*size+x)*4u+3u]!=0;
        rows+=opaque?1u:0u;
      }
      return rows;
    };
    Check(height(compact)>2u*height(strip));
    Check(FitPcSingleKeyPromptImage(wide_space,128,32,size,size,"MouseLeft")==strip);
  }
  Check(FitPcSingleKeyPromptImage(wide_space,128,32,128,32,"Space")==wide_space);
  Check(FitPcSingleKeyPromptImage(wide_space,32,32,32,32,"Space").empty());
  const auto compact_cell=FitPcSingleKeyPromptImage(wide_space,128,32,64,64,"Space");
  const auto compact_atlas=FitPcMashPromptImage(compact_cell,64,64,false);
  Check(compact_atlas.size()==256u*64u*4u);
  for(uint32_t frame=0;frame<4u;++frame)for(uint32_t y=0;y<64u;++y)
    Check(std::equal(compact_cell.data()+size_t(y)*64u*4u,
      compact_cell.data()+size_t(y+1u)*64u*4u,
      compact_atlas.data()+(size_t(y)*256u+frame*64u)*4u));
  auto mips=BuildPcPromptMips({255,0,0,255,0,0,0,0,0,0,0,0,0,0,0,0},2,2,2);
  Check(mips.size()==2 && mips[1].width==1 && mips[1].height==1);
  Check(mips[1].rgba==std::vector<uint8_t>({255,0,0,64}));
  auto odd=BuildPcPromptMips(std::vector<uint8_t>(5u*3u*4u,255),5,3,3);
  Check(odd.size()==3 && odd[1].width==2 && odd[1].height==1 && odd[2].rgba.size()==4);
  Check(BuildPcPromptMips(std::vector<uint8_t>(16,255),2,2,3).empty());
  // A streamed UI texture starts at the actual guest-visible mip.
  // Upload only the suffix and preserve every relative LOD.
  const auto full=BuildPcPromptMips(RasterPcKeycap("Space",64,32),64,32,7);
  Check(full.size()==7);
  for(uint32_t base=0;base<full.size();++base) {
    const auto w=hulk::eor::gpu::PlanOriginalMipWindow(64,32,7,
        full[base].width,full[base].height);
    Check(w && w->base==base && w->count==full.size()-base);
    for(uint32_t level=0;level<w->count;++level) {
      const auto& mip=full[w->base+level];
      Check(mip.width==std::max(1u,full[base].width>>level));
      Check(mip.height==std::max(1u,full[base].height>>level));
      Check(mip.rgba.size()==size_t(mip.width)*mip.height*4u);
    }
  }
  Check(!hulk::eor::gpu::PlanOriginalMipWindow(64,32,7,32,8));

  // The retail PC image may be larger than the console glyph slot.
  // Centre sampling preserves both outer texels and the middle of 5->3.
  std::vector<uint8_t> pattern(5u*5u*4u);
  for(uint32_t y=0;y<5;++y)for(uint32_t x=0;x<5;++x){
    const auto i=(y*5u+x)*4u;
    pattern[i]=static_cast<uint8_t>(x);
    pattern[i+1]=static_cast<uint8_t>(y);
    pattern[i+3]=255;
  }
  const auto reduced=FitPcPromptImage(pattern,5,5,3,3);
  Check(reduced.size()==3u*3u*4u);
  for(uint32_t y=0;y<3;++y)for(uint32_t x=0;x<3;++x){
    const auto i=(y*3u+x)*4u;
    Check(reduced[i]==x*2u && reduced[i+1]==y*2u && reduced[i+3]==255);
  }
  // A one-pixel stroke between sample centres must not disappear.
  // Transparent colored neighbors cannot darken or tint the visible stroke.
  std::vector<uint8_t> stroke(5u*5u*4u);
  for(uint32_t y=0;y<5;++y)for(uint32_t x=0;x<5;++x) {
    const auto i=(y*5u+x)*4u;
    stroke[i+2]=255;
    if(x==1u){stroke[i]=255;stroke[i+2]=0;stroke[i+3]=255;}
  }
  const auto filtered=FitPcPromptImage(stroke,5,5,3,3);
  Check(filtered.size()==36u);
  for(uint32_t y=0;y<3;++y) {
    const auto i=y*12u;
    Check(filtered[i]==255u && filtered[i+2]==0u && filtered[i+3]==102u);
    Check(filtered[i+4]==255u && filtered[i+6]==0u && filtered[i+7]==51u);
    Check(filtered[i+11]==0u);
  }
  // Whole-scale enlargements retain exact, uniform source texel blocks.
  const auto enlarged=FitPcPromptImage(pattern,5,5,10,10);
  Check(enlarged.size()==10u*10u*4u);
  for(uint32_t y=0;y<10;++y)for(uint32_t x=0;x<10;++x){
    const auto i=(y*10u+x)*4u;
    Check(enlarged[i]==x/2u && enlarged[i+1]==y/2u && enlarged[i+3]==255);
  }
}
