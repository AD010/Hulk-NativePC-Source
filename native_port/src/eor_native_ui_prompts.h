#pragma once
// Original EoR UI texture slots, not an overlay. Original hashes are
// cross-checked in the decoded PC/Xbox360 texture indices. The label
// must come from the same NativePC binding consumed by the input bridge.
#include "native_pc_bindings.h"
#include "eor_verified_sampler_bindings.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <optional>
#include <map>
#include <vector>
#include <bit>
#include <cmath>
#include <utility>

namespace hulk::eor::ui {
// Published by actual slot-zero input arbitration, not an assumption
// from startup configuration. Remains stable during focus loss/pause.
inline std::atomic<bool> g_pc_prompt_input_active{false};
inline void PublishPcPromptInput(bool keyboard) noexcept {
  g_pc_prompt_input_active.store(keyboard,std::memory_order_release);
}
inline bool PcPromptInputActive() noexcept {
  return g_pc_prompt_input_active.load(std::memory_order_acquire);
}
// Stable defaults for the standalone XEX/Win32 host, which has no ReX
// CVar registry. Keep these tokens identical to native_input_win.cpp; the
// renderer uses them only when the real Windows keyboard owns input slot zero.
inline std::string_view DefaultPcPromptBinding(std::string_view key) noexcept {
  if(key=="hulk_bind_confirm")return "Space";
  if(key=="hulk_bind_back")return "F";
  if(key=="hulk_bind_primary")return "MouseLeft";
  if(key=="hulk_bind_secondary")return "MouseRight";
  if(key=="hulk_bind_lt")return "Shift";
  if(key=="hulk_bind_rt")return "Ctrl";
  if(key=="hulk_bind_lb")return "Q";
  if(key=="hulk_bind_rb")return "R";
  if(key=="hulk_bind_start")return "Enter";
  if(key=="hulk_bind_select")return "Tab";
  if(key=="hulk_bind_menu_up")return "Up";
  if(key=="hulk_bind_menu_down")return "Down";
  if(key=="hulk_bind_menu_left")return "Left";
  if(key=="hulk_bind_menu_right")return "Right";
  if(key=="hulk_bind_forward")return "W";
  if(key=="hulk_bind_left")return "A";
  if(key=="hulk_bind_backward")return "S";
  if(key=="hulk_bind_right")return "D";
  return {};
}
inline std::string_view PcPromptBinding(uint32_t source_hash) noexcept {
  switch(source_hash) {
    case 0x16FEB6A7u:return "hulk_bind_confirm";
    case 0x044B1949u:return "hulk_bind_back";
    case 0x3BEFAEB2u:return "hulk_bind_primary";
    case 0x8353C9D7u:return "hulk_bind_secondary";
    case 0xD9E8AD12u:return "hulk_bind_lt";
    case 0x063884F1u:return "hulk_bind_rt";
    case 0xAC9AA551u:return "hulk_bind_lb";
    case 0x734A8CB2u:return "hulk_bind_rb";
    case 0xB3951152u:return "hulk_bind_start";
    case 0xEC6B934Cu:return "hulk_bind_select";
    case 0xC76C7AB4u:return "hulk_bind_menu_up";
    case 0x9E32DFE1u:return "hulk_bind_menu_down";
    case 0x6E62BB29u:return "hulk_bind_menu_left";
    case 0xEBDDBBC2u:return "hulk_bind_menu_right";
    default:return {};
  }
}
// The four PressRepeatedly widget models in the source UI DATASET have
// these separate animated button textures in blinn1; blinn21 uses the
// shared 88E94895 ring. Never classify that ring as a key image.
inline std::string_view PcMashPromptBinding(uint32_t hash) noexcept {
  switch(hash) {
    case 0x1f3a12c6u:return "hulk_bind_confirm";
    case 0x36f2a634u:return "hulk_bind_back";
    case 0x24662286u:return "hulk_bind_primary";
    case 0x8a0eb317u:return "hulk_bind_secondary";
    default:return {};
  }
}
inline std::string_view KnownPcMashPromptAsset(std::string_view token) noexcept {
  if(token=="MouseLeft")return "ui_mouse_1_mash_animtexture_da";
  if(token=="MouseRight")return "ui_mouse_2_mash_animtexture_da";
  if(token=="F")return "ui_pckey_f_mash_animtexture_da";
  if(token=="Space")return "ui_pckey_space_mash_animtexture_da";
  return {};
}
// The actual archived button artwork, independently authenticated by
// the original material and sampled pixel resource, identifies the prompt.
// HUD projection classification is NOT a texture identity: original UI
// can render into an offscreen pass before the full-screen composite.
inline bool IsVerifiedPcPromptTexture(
    const gpu::VerifiedEorSampler& sampler,uint32_t uploaded_hash) noexcept {
  return uploaded_hash && sampler.original_texture_hash==uploaded_hash &&
     sampler.stage==gpu::OriginalSamplerStage::Pixel &&
     sampler.original_fetch_register<16u &&
     !sampler.original_resolved_guest_object &&
     !sampler.original_runtime_texture_guest_object &&
     sampler.original_material_ownership_verified &&
     sampler.original_shader_fetch_slot_verified &&
     sampler.original_texture_format_and_mips_verified;
}
inline std::string_view PcPromptBindingForVerifiedTexture(
    const gpu::VerifiedEorSampler& sampler,uint32_t uploaded_hash) noexcept {
  return IsVerifiedPcPromptTexture(sampler,uploaded_hash)?
      PcPromptBinding(uploaded_hash):std::string_view{};
}
// Original ui_xbox360_dpad_da is a FOUR-direction prompt, not one button.
inline constexpr uint32_t kDirectionalPromptHash=0x6592347Eu;
// Both hashes resolve in the original PC and Xbox360 Texture indices.
// Analog movement is independent of the menu D-pad mappings.
inline constexpr uint32_t kLeftAnalogPromptHash=0xee255cf0u;
inline constexpr uint32_t kRightAnalogPromptHash=0x8ed48b65u;
inline constexpr std::array<std::string_view,4> kMovementPromptBindings{
    "hulk_bind_forward","hulk_bind_left","hulk_bind_backward","hulk_bind_right"};
inline constexpr std::array<std::string_view,4> kDirectionalPromptBindings{
    "hulk_bind_menu_up","hulk_bind_menu_left","hulk_bind_menu_down","hulk_bind_menu_right"};
inline bool IsVerifiedPcDirectionalPrompt(
    const gpu::VerifiedEorSampler& sampler,uint32_t uploaded_hash) noexcept {
  return (uploaded_hash==kDirectionalPromptHash || uploaded_hash==kLeftAnalogPromptHash) &&
      IsVerifiedPcPromptTexture(sampler,uploaded_hash);
}
inline std::string DirectionalPromptCacheKey(
    const std::array<std::string_view,4>& tokens) {
  std::string result;
  for(auto token:tokens) {
    if(!options::IsBindingToken(token))return {};
    if(!result.empty())result+='|';
    result+=token;
  }
  return result;
}
inline std::string_view FirstPromptToken(std::string_view bindings) noexcept {
  std::string_view token;
  options::AnyBindingKey(bindings,[&](std::string_view key) {
    // The PC settings persistence and input token vocabulary own the
    // canonical spelling. Do not maintain a separate graphics parser.
    token=options::CanonicalBindingKey(key);
    return !token.empty();
  });
  return token;
}
inline std::string PromptLabel(std::string_view token) {
  if(!options::IsBindingToken(token))return {};
  if(token=="MouseLeft")return "LMB";
  if(token=="MouseRight")return "RMB";
  if(token=="MouseMiddle")return "MMB";
  std::string label(token);
  for(auto& c:label)if(c>='a' && c<='z')c=char(c-'a'+'A');
  return label;
}
// Both original PC composite images are in HEORPCU1. Match the exact
// four-key mapping; custom arrangements use generated individual keycaps.
inline std::string_view KnownPcDirectionalPromptAsset(
    const std::array<std::string_view,4>& tokens) noexcept {
  if(tokens==std::array<std::string_view,4>{"W","A","S","D"})return "ui_key_wasd_da";
  if(tokens==std::array<std::string_view,4>{"Up","Left","Down","Right"})return "ui_key_cursorkeys_da";
  return {};
}
inline std::string_view KnownPcPromptAsset(std::string_view token) noexcept {
  // These names are actual retail PC archive entries, not invented hashes.
  if(token=="Space")return "ui_key_space_da";
  if(token=="MouseLeft")return "ui_mouse_leftbutton_da";
  if(token=="MouseRight")return "ui_mouse_rightbutton_da";
  if(token=="MouseMiddle")return "ui_mouse_middlebutton_da";
  if(token=="Enter")return "ui_key_enter_da";
  if(token=="Tab")return "ui_key_tab_da";
  if(token=="Esc")return "ui_key_escape_da";
  if(token=="Ctrl")return "ui_key_leftcontrol_da";
  if(token=="Shift")return "ui_key_leftshift_da";
  if(token=="F")return "ui_key_f_da";
  if(token=="M")return "ui_key_m_da";
  if(token=="1")return "ui_key_1_da";
  if(token=="2")return "ui_key_2_da";
  if(token=="3")return "ui_key_3_da";
  if(token=="4")return "ui_key_4_da";
  return {};
}
// Native PC resource selection, separate from GPU storage and Xbox art.
// The original archive identity authenticates the action at the boundary;
// all subsequent image choice is expressed in canonical PC binding tokens.
// This does not rewrite the retail widget's original resource reference.
using PcPromptBindings=std::map<std::string,std::string,std::less<>>;
struct PcPromptSelection {
  bool directional=false;
  std::string_view token{};
  std::array<std::string_view,4> directions{};
  std::string_view asset{};
  bool mouse_motion=false;
  bool mash=false;
  std::string Identity() const {
    if(mash)return std::string("Mash:")+std::string(token);
    if(mouse_motion)return "MouseMotion";
    return directional?DirectionalPromptCacheKey(directions):std::string(token);
  }
};
inline std::optional<PcPromptSelection> ResolvePcPrompt(
    const gpu::VerifiedEorSampler& sampler,uint32_t uploaded_hash,
    const PcPromptBindings& bindings) noexcept {
  if(bindings.empty() || !IsVerifiedPcPromptTexture(sampler,uploaded_hash))return {};
  PcPromptSelection selected;
  const auto lookup=[&](std::string_view key) noexcept {
    const auto it=bindings.find(key);
    return it==bindings.end()?std::string_view{}:FirstPromptToken(it->second);
  };
  if(uploaded_hash==kRightAnalogPromptHash) {
    // The same stock stick art is used by both the move and click
    // instructions. Use the original generic PC mouse image, not LMB
    // or a fabricated binding for camera motion. Text remains authored.
    selected.mouse_motion=true;
    selected.asset="ui_mouse_da";
  } else if(uploaded_hash==kDirectionalPromptHash || uploaded_hash==kLeftAnalogPromptHash) {
    selected.directional=true;
    const auto& keys=uploaded_hash==kLeftAnalogPromptHash?kMovementPromptBindings:kDirectionalPromptBindings;
    for(size_t i=0;i<selected.directions.size();++i) {
      selected.directions[i]=lookup(keys[i]);
      if(selected.directions[i].empty())return {};
    }
    selected.asset=KnownPcDirectionalPromptAsset(selected.directions);
  } else {
    auto binding=PcMashPromptBinding(uploaded_hash);
    selected.mash=!binding.empty();
    if(!selected.mash)binding=PcPromptBinding(uploaded_hash);
    if(binding.empty())return {};
    selected.token=lookup(binding);
    if(selected.token.empty())return {};
    selected.asset=selected.mash?KnownPcMashPromptAsset(selected.token):
        KnownPcPromptAsset(selected.token);
  }
  return selected;
}
inline constexpr std::array<std::array<uint8_t,7>,36> kKeyFont{{
  {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
  {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
  {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {31,4,4,4,4,4,31},
  {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
  {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
  {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
  {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
  {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
  {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
  {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
  {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
  {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
  {14,17,17,15,1,1,14}
}};
// A readable keycap when the user's original PC art is unavailable.
// Pixel dimensions are identical to the original Xbox glyph allocation,
// so no shader/UV/layout assumption changes. Transparent outside the key.
inline std::vector<uint8_t> RasterPcKeycap(std::string_view token,
    uint32_t width,uint32_t height) {
  auto label=PromptLabel(token);
  if(label.empty() || width<16 || height<16 || width>256 || height>256)return {};
  // The original pad artwork can occupy only a 16x16 texture. Never
  // retain a pad icon solely because its mapped PC key has a long name.
  const uint32_t margin=width<32u?4u:6u;
  const auto fits=[&](std::string_view value) {
    return value.size()*6u-1u<=width-margin;
  };
  if(!fits(label)) {
    constexpr std::array<std::array<std::string_view,3>,14> names{{
      {"SPACE","SPC","SP"},{"ENTER","ENT","EN"},{"SHIFT","SHF","SH"},
      {"CTRL","CTL","CT"},{"ALT","ALT","AL"},{"ESC","ESC","ES"},
      {"TAB","TAB","TB"},{"UP","UP","UP"},{"DOWN","DWN","DN"},
      {"LEFT","LFT","LF"},{"RIGHT","RGT","RT"},{"LMB","LMB","LM"},
      {"RMB","RMB","RM"},{"MMB","MMB","MM"}
    }};
    for(const auto& name:names)if(label==name[0]) {
      label=fits(name[1])?name[1]:name[2];
      break;
    }
  }
  const auto letters=static_cast<uint32_t>(label.size());
  const auto units=letters*6u-1u;
  const auto scale=std::min((width-margin)/units,(height-8u)/7u);
  if(!scale)return {};
  std::vector<uint8_t> pixels(size_t(width)*height*4u);
  auto pixel=[&](uint32_t x,uint32_t y,std::array<uint8_t,4> rgba){
    const auto i=(size_t(y)*width+x)*4u;
    std::copy(rgba.begin(),rgba.end(),pixels.begin()+static_cast<ptrdiff_t>(i));
  };
  const uint32_t left=1,top=height/8u,right=width-2u,bottom=height-1u-top;
  for(uint32_t y=top;y<=bottom;++y)for(uint32_t x=left;x<=right;++x){
    if((x==left||x==right)&&(y==top||y==bottom))continue;
    pixel(x,y,(x==left||x==right||y==top||y==bottom)?
          std::array<uint8_t,4>{208,218,195,255}:
          std::array<uint8_t,4>{19,28,22,255});
  }
  const auto x0=(width-units*scale)/2u,y0=(height-7u*scale)/2u;
  for(uint32_t i=0;i<letters;++i){
    const char c=label[i];
    const auto index=static_cast<size_t>(c>='A'&&c<='Z'?c-'A':26+c-'0');
    if(index>=kKeyFont.size())return {};
    for(uint32_t y=0;y<7;++y)for(uint32_t x=0;x<5;++x)
      if(kKeyFont[index][y]&(1u<<(4u-x)))
        for(uint32_t dy=0;dy<scale;++dy)for(uint32_t dx=0;dx<scale;++dx)
          pixel(x0+(i*6u+x)*scale+dx,y0+y*scale+dy,{245,248,236,255});
  }
  return pixels;
}
// sRGB sampling converts RGB to linear light, never alpha.
inline uint32_t PromptFilterChannel(uint8_t value,bool srgb) noexcept {
  if(!srgb)return value;
  static const auto table=[] {
    std::array<uint32_t,256> values{};
    for(size_t i=0;i<values.size();++i) {
      const double v=double(i)/255.0;
      const double linear=v<=0.04045?v/12.92:std::pow((v+0.055)/1.055,2.4);
      values[i]=static_cast<uint32_t>(std::lround(linear*65535.0));
    }
    return values;
  }();
  return table[value];
}
inline uint8_t PromptEncodeChannel(uint64_t sum,uint64_t alpha,bool srgb) noexcept {
  if(!alpha)return 0;
  if(!srgb)return static_cast<uint8_t>((sum+alpha/2u)/alpha);
  const double linear=double(sum)/(double(alpha)*65535.0);
  const double encoded=linear<=0.0031308?12.92*linear:
      1.055*std::pow(linear,1.0/2.4)-0.055;
  return static_cast<uint8_t>(std::lround(std::clamp(encoded,0.0,1.0)*255.0));
}
// Use the retail PC image, aspect-preserving, in the exact original
// live Xbox glyph extent. No non-uniform stretching of keyboard artwork.
inline std::vector<uint8_t> FitPcPromptImage(const std::vector<uint8_t>& src,
    uint32_t sw,uint32_t sh,uint32_t w,uint32_t h,bool srgb=false) {
  if(!sw || !sh || sw>4096 || sh>4096 || !w || !h || w>256 || h>256 ||
     src.size()!=size_t(sw)*sh*4u)return {};
  auto tw=w,th=h;
  if(uint64_t(w)*sh<=uint64_t(h)*sw)th=std::max(1u,uint32_t(uint64_t(w)*sh/sw));
  else tw=std::max(1u,uint32_t(uint64_t(h)*sw/sh));
  std::vector<uint8_t> result(size_t(w)*h*4u);
  const auto ox=(w-tw)/2u,oy=(h-th)/2u;
  for(uint32_t y=0;y<th;++y)for(uint32_t x=0;x<tw;++x){
    const auto to=(size_t(y+oy)*w+x+ox)*4u;
    if(tw>=sw && th>=sh) {
      const auto sy=uint64_t(2u*y+1u)*sh/(2u*th);
      const auto sx=uint64_t(2u*x+1u)*sw/(2u*tw);
      const auto from=(size_t(sy)*sw+sx)*4u;
      std::copy_n(src.data()+from,4,result.data()+to);
      continue;
    }
    // When reducing retail PC artwork, integrate the actual fractional
    // source footprint in premultiplied alpha. Nearest-centre sampling
    // discards thin strokes and makes glyphs shimmer after a mip change.
    // Use integer coverage weights: no precision loss or platform-specific
    // rounding. Preserve exact texel replication for non-reducing axes.
    const uint64_t x0=uint64_t(x)*sw,x1=uint64_t(x+1u)*sw;
    const uint64_t y0=uint64_t(y)*sh,y1=uint64_t(y+1u)*sh;
    const bool reduce_x=tw<sw,reduce_y=th<sh;
    const uint64_t sx0=reduce_x?x0/tw:uint64_t(2u*x+1u)*sw/(2u*tw);
    const uint64_t sy0=reduce_y?y0/th:uint64_t(2u*y+1u)*sh/(2u*th);
    const uint64_t sx1=reduce_x?(x1+tw-1u)/tw:sx0+1u;
    const uint64_t sy1=reduce_y?(y1+th-1u)/th:sy0+1u;
    uint64_t coverage=0,alpha=0;
    std::array<uint64_t,3> rgb{};
    for(uint64_t sy=sy0;sy<sy1;++sy)for(uint64_t sx=sx0;sx<sx1;++sx) {
      const uint64_t wx=reduce_x?std::min(x1,(sx+1u)*tw)-std::max(x0,sx*tw):1u;
      const uint64_t wy=reduce_y?std::min(y1,(sy+1u)*th)-std::max(y0,sy*th):1u;
      const uint64_t weight=wx*wy;
      const auto from=(size_t(sy)*sw+size_t(sx))*4u;
      const uint64_t a=src[from+3u]*weight;
      coverage+=weight;alpha+=a;
      for(size_t c=0;c<3;++c)rgb[c]+=uint64_t(PromptFilterChannel(src[from+c],srgb))*a;
    }
    if(alpha)for(size_t c=0;c<3;++c)
      result[to+c]=PromptEncodeChannel(rgb[c],alpha,srgb);
    result[to+3u]=static_cast<uint8_t>((alpha+coverage/2u)/coverage);
  }
  return result;
}
// A wide PC Space/Enter texture can become a nearly unreadable strip
// when the original controller button owns a square slot. Reuse the
// existing compact PC keycap renderer in that specific case. This is a
// native keyboard presentation choice, not a modification of the EoR
// widget geometry, sampled mip lattice, action binding or source ring.
inline std::vector<uint8_t> FitPcSingleKeyPromptImage(const std::vector<uint8_t>& src,
    uint32_t sw,uint32_t sh,uint32_t w,uint32_t h,std::string_view token,bool srgb=false) {
  if(!sw || !sh || sw>4096u || sh>4096u || !w || !h || w>256u || h>256u ||
     src.size()!=size_t(sw)*sh*4u)return {};
  if((token=="Space" || token=="Enter") && uint64_t(sw)*h>2ull*sh*w) {
    auto compact=RasterPcKeycap(token,w,h);
    if(!compact.empty())return compact;
  }
  return FitPcPromptImage(src,sw,sh,w,h,srgb);
}
// Actual retail PC mash textures have two horizontal frames; the USA
// Xbox texture descriptor for all four buttons is 256x64, BC3, one mip,
// four 64x64 frames. Preserve the source frame boundaries and sample the
// authored PC two-frame cycle at the four normalized frame times.
// Do not resize the whole strip (which crosses frame boundaries).
inline std::vector<uint8_t> FitPcMashPromptImage(const std::vector<uint8_t>& src,
    uint32_t sw,uint32_t sh,bool animated,bool srgb=false) {
  if(!sw || !sh || sw>256u || sh>256u ||
     src.size()!=size_t(sw)*sh*4u ||
     (animated && (sh!=32u || (sw!=64u && sw!=128u))))return {};
  const uint32_t count=animated?2u:1u,cell=sw/count;
  std::vector<uint8_t> result(256u*64u*4u);
  for(uint32_t frame=0;frame<4u;++frame) {
    const uint32_t source_frame=frame*count/4u;
    std::vector<uint8_t> art(size_t(cell)*sh*4u);
    for(uint32_t y=0;y<sh;++y)
      std::copy_n(src.data()+(size_t(y)*sw+source_frame*cell)*4u,
                  size_t(cell)*4u,art.data()+size_t(y)*cell*4u);
    auto fitted=FitPcPromptImage(art,cell,sh,64u,64u,srgb);
    if(fitted.size()!=64u*64u*4u)return {};
    for(uint32_t y=0;y<64u;++y)
      std::copy_n(fitted.data()+size_t(y)*64u*4u,64u*4u,
                  result.data()+(size_t(y)*256u+frame*64u)*4u);
  }
  return result;
}
// Four independently configured keycaps: top is Up, bottom is Left/Down/Right.
// Render at a legible intermediate size when the original glyph is small;
// area filtering preserves strokes without changing the source mip lattice.
inline std::vector<uint8_t> RasterPcDirectionalKeycaps(
    const std::array<std::string_view,4>& tokens,uint32_t w,uint32_t h,bool srgb=false) {
  if(w<16u || h<16u || w>256u || h>256u ||
     DirectionalPromptCacheKey(tokens).empty())return {};
  const uint32_t tw=w/3u,th=h/2u;
  const uint32_t x0=(w-3u*tw)/2u,y0=(h-2u*th)/2u;
  std::vector<uint8_t> result(size_t(w)*h*4u);
  for(uint32_t i=0;i<4u;++i) {
    const uint32_t rw=std::max(tw,32u),rh=std::max(th,16u);
    auto tile=RasterPcKeycap(tokens[i],rw,rh);
    if(tile.empty())return {};
    tile=FitPcPromptImage(tile,rw,rh,tw,th,srgb);
    if(tile.size()!=size_t(tw)*th*4u)return {};
    const uint32_t x=x0+(i==0u?tw:(i-1u)*tw),y=y0+(i==0u?0u:th);
    for(uint32_t row=0;row<th;++row)
      std::copy_n(tile.data()+size_t(row)*tw*4u,size_t(tw)*4u,
                  result.data()+(size_t(y+row)*w+x)*4u);
  }
  return result;
}
// Native replacement art owns its complete mip chain. Preserve straight
// alpha while filtering (transparent padding must not darken edge pixels).
struct PcPromptMip {uint32_t width,height;std::vector<uint8_t> rgba;};
inline std::vector<PcPromptMip> BuildPcPromptMips(std::vector<uint8_t> rgba,
    uint32_t width,uint32_t height,uint32_t levels,bool srgb=false) {
  if(!width || !height || width>256u || height>256u || !levels ||
     levels>static_cast<uint32_t>(std::bit_width(std::max(width,height))) ||
     rgba.size()!=size_t(width)*height*4u)return {};
  std::vector<PcPromptMip> out;out.reserve(levels);
  out.push_back({width,height,std::move(rgba)});
  while(out.size()<levels) {
    const auto& src=out.back();
    const uint32_t w=std::max(1u,src.width/2u),h=std::max(1u,src.height/2u);
    PcPromptMip dst{w,h,std::vector<uint8_t>(size_t(w)*h*4u)};
    for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
      // Integrate fractional edge coverage for odd mip extents.
      const uint32_t x0=x*src.width,x1=(x+1u)*src.width;
      const uint32_t y0=y*src.height,y1=(y+1u)*src.height;
      uint64_t alpha=0,n=0;std::array<uint64_t,3> sum{};
      for(uint32_t sy=y0/h;sy<(y1+h-1u)/h;++sy)
        for(uint32_t sx=x0/w;sx<(x1+w-1u)/w;++sx) {
          const uint32_t wx=std::min(x1,(sx+1u)*w)-std::max(x0,sx*w);
          const uint32_t wy=std::min(y1,(sy+1u)*h)-std::max(y0,sy*h);
          const uint64_t weight=uint64_t(wx)*wy;
          const auto i=(size_t(sy)*src.width+sx)*4u;
          const uint64_t a=src.rgba[i+3u]*weight;alpha+=a;n+=weight;
          for(size_t c=0;c<3u;++c)
            sum[c]+=uint64_t(PromptFilterChannel(src.rgba[i+c],srgb))*a;
        }
      const auto i=(size_t(y)*w+x)*4u;
      if(alpha)for(size_t c=0;c<3u;++c)
        dst.rgba[i+c]=PromptEncodeChannel(sum[c],alpha,srgb);
      dst.rgba[i+3u]=static_cast<uint8_t>((alpha+n/2u)/n);
    }
    out.push_back(std::move(dst));
  }
  return out;
}
} // namespace hulk::eor::ui
