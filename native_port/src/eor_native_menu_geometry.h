#pragma once
// Source-authenticated frontend geometry. No desktop-pixel constants.
// Original USA OBJECTS.ARC and PC-low OBJECTS(2).ARC agree on the four
// authored title row translations. The added row continues their spacing.
#include "eor_original_widget_api.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>

namespace hulk::eor::ui {
using UiMatrix=std::array<float,16>;
inline constexpr UiMatrix ExitTitleLocalMatrix() noexcept {
  constexpr float x=std::bit_cast<float>(0xc09e26a4u);
  constexpr float settings=std::bit_cast<float>(0xc025da66u);
  constexpr float extras=std::bit_cast<float>(0xc00e9da6u);
  return {1,0,0,0, 0,1,0,0, 0,0,1,0, x,settings+(settings-extras),0,1};
}
inline bool FiniteUiMatrix(const UiMatrix& m) noexcept {
  for(float value:m)if(!std::isfinite(value))return false;
  return true;
}
inline bool AffineUiMatrix(const UiMatrix& m) noexcept {
  return FiniteUiMatrix(m) && std::abs(m[3])<0.0001f &&
    std::abs(m[7])<0.0001f && std::abs(m[11])<0.0001f &&
    std::abs(m[15]-1.0f)<0.0001f;
}
inline UiMatrix MultiplyUiMatrices(const UiMatrix& a,const UiMatrix& b) noexcept {
  UiMatrix out{};
  for(size_t i=0;i<4;++i)for(size_t j=0;j<4;++j)
    for(size_t k=0;k<4;++k)out[i*4+j]+=a[i*4+k]*b[k*4+j];
  return out;
}
template<class Read>
std::optional<UiMatrix> ReadUiMatrix(uint32_t object,uint32_t offset,Read& read) {
  UiMatrix out{};
  for(uint32_t i=0;i<16;++i) {
    const auto word=WidgetWord(object,offset+i*4u,read);
    if(!word)return {};
    out[i]=std::bit_cast<float>(*word);
  }
  if(!FiniteUiMatrix(out))return {};
  return out;
}
inline std::array<float,4> TransformUiPoint(const std::array<float,4>& p,
                                            const UiMatrix& m) noexcept {
  std::array<float,4> out{};
  for(size_t i=0;i<4;++i)for(size_t k=0;k<4;++k)out[i]+=p[k]*m[k*4+i];
  return out;
}
struct UiPoint {float x=0,y=0;};
struct UiRect {
  float left=0,top=0,right=0,bottom=0;
  bool Contains(UiPoint p)const noexcept {
    return p.x>=left && p.x<right && p.y>=top && p.y<bottom;
  }
};
// Exact world-to-clip path of GetScreenPosition_v:
// 825B8FF8 -> 821EAF68 -> 826053C8 -> 825E2908 -> 8229C5A8.
// 825E2908 applies the absolute camera scales after division by W;
// for normalized viewport coordinates those scales cancel.
template<class Read>
bool VerifyNativeUiProjectionAbi(Read& read) {
  constexpr std::array<WidgetCodePin,7> pins{{
    {0x825B8FF8u,28u,0x762d1c2d7aed3ea1ull},
    {0x8264D968u,168u,0x4966b404eeca7cb6ull},
    {0x821EAF68u,84u,0x341e1b44f9b09ec1ull},
    {0x826053C8u,116u,0xf4e1336ff4f3d0d7ull},
    {0x825E2908u,216u,0xca9dfbfffb3db975ull},
    {0x82A43F4Cu,16u,0}, // trampoline checked explicitly below
    {0x8229C5A8u,196u,0xd908f71edf7c6c52ull}
  }};
  std::array<uint8_t,216> bytes{};
  for(const auto& p:pins) {
    if(!p.fnv)continue;
    if(!read(p.address,bytes.data(),p.length))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<p.length;++i)h=(h^bytes[i])*0x100000001b3ull;
    if(h!=p.fnv)return false;
  }
  return WidgetWord(0x82A43F4Cu,0,read)==0x3d60821fu &&
    WidgetWord(0x82A43F4Cu,4,read)==0x396baf68u &&
    WidgetWord(0x82A43F4Cu,8,read)==0x7d6903a6u &&
    WidgetWord(0x82A43F4Cu,12,read)==0x4e800420u &&
    WidgetWord(0x82A4BE5Cu,0,read)==0x3d60822au &&
    WidgetWord(0x82A4BE5Cu,4,read)==0x396bc5a8u &&
    WidgetWord(0x82A4BE5Cu,8,read)==0x7d6903a6u &&
    WidgetWord(0x82A4BE5Cu,12,read)==0x4e800420u &&
    WidgetWord(0x82E2F85Cu,0,read)==0x8206C578u &&
    WidgetWord(0x82E2F85Cu,4,read)==0x8264D968u;
}
template<class Read>
std::optional<UiMatrix> ReadOriginalUiCamera(uint32_t owner,Read& read) {
  const auto scene=WidgetWord(owner,96,read);
  const auto world=scene?WidgetWord(*scene,1832,read):std::nullopt;
  const auto instance=world?WidgetWord(*world,0,read):std::nullopt;
  const auto camera=instance?WidgetWord(*instance,316,read):std::nullopt;
  if(!camera || !*camera)return {};
  const auto sx=WidgetWord(*camera,464,read),sy=WidgetWord(*camera,468,read);
  if(!sx || !sy || !std::isfinite(std::bit_cast<float>(*sx)) ||
     !std::isfinite(std::bit_cast<float>(*sy)) ||
     std::abs(std::bit_cast<float>(*sx))<0.0001f ||
     std::abs(std::bit_cast<float>(*sy))<0.0001f)return {};
  return ReadUiMatrix(*camera,304,read);
}
inline std::optional<UiPoint> ProjectOriginalUiPoint(const UiMatrix& world,
    const UiMatrix& camera,float x,float y) noexcept {
  if(!AffineUiMatrix(world) || !FiniteUiMatrix(camera))return {};
  const auto clip=TransformUiPoint(TransformUiPoint({x,y,0,1},world),camera);
  if(!std::isfinite(clip[3]) || clip[3]<=0.0001f)return {};
  const UiPoint out{0.5f+0.5f*clip[0]/clip[3],0.5f-0.5f*clip[1]/clip[3]};
  if(!std::isfinite(out.x) || !std::isfinite(out.y))return {};
  return out;
}
// Horizontal extent is the authored label transform. Vertical boundaries
// are midpoints of the actual projected row centers, not guessed pixel
// rectangles. Reject overlapping, inverted, clipped or animated layouts.
struct UiRowAnchor {float left=0,right=0,center_y=0;};
template<class Read>
std::optional<UiRowAnchor> ReadOriginalUiRow(uint32_t text,
    const UiMatrix& camera,Read& read) {
  const auto world=ReadUiMatrix(text,32,read);
  if(!world)return {};
  const auto l=ProjectOriginalUiPoint(*world,camera,-0.5f,0);
  const auto r=ProjectOriginalUiPoint(*world,camera,0.5f,0);
  const auto c=ProjectOriginalUiPoint(*world,camera,0,0);
  if(!l || !r || !c || l->x>=r->x || std::abs(l->y-r->y)>0.015f)return {};
  if(l->x<0 || r->x>1 || c->y<=0 || c->y>=1)return {};
  return UiRowAnchor{l->x,r->x,c->y};
}
template<size_t N>
std::optional<std::array<UiRect,N>> BuildNativeUiHitRegions(
    const std::array<UiRowAnchor,N>& rows) noexcept {
  static_assert(N>=2);
  std::array<UiRect,N> result{};
  for(size_t i=0;i<N;++i) {
    const auto& r=rows[i];
    if(!std::isfinite(r.left) || !std::isfinite(r.right) ||
       !std::isfinite(r.center_y) || r.left<0 || r.right>1 ||
       r.right-r.left<0.008f || r.center_y<=0 || r.center_y>=1)return {};
    const float above=i?r.center_y-rows[i-1].center_y:rows[1].center_y-r.center_y;
    const float below=i+1<N?rows[i+1].center_y-r.center_y:above;
    if(above<0.005f || below<0.005f || above>0.25f || below>0.25f)return {};
    const float top=r.center_y-above*0.5f,bottom=r.center_y+below*0.5f;
    if(top<0 || bottom>1)return {};
    result[i]={r.left,top,r.right,bottom};
  }
  return result;
}
// Preserve the original logical row IDs when the retail page hides a
// platform-specific choice. Empty rectangles never participate in hit tests.
inline std::optional<std::array<UiRect,5>> BuildVisibleFrontendHitRegions(
    const std::array<std::optional<UiRowAnchor>,5>& rows) noexcept {
  // Only OnlineChoice (logical row 1) is optional. Missing any other
  // authored row is a transition or an unverified layout, not absence.
  if(!rows[0] || !rows[2] || !rows[3] || !rows[4])return {};
  if(rows[1]) {
    const std::array<UiRowAnchor,5> all{*rows[0],*rows[1],*rows[2],*rows[3],*rows[4]};
    return BuildNativeUiHitRegions(all);
  }
  const std::array<UiRowAnchor,4> visible{*rows[0],*rows[2],*rows[3],*rows[4]};
  const auto regions=BuildNativeUiHitRegions(visible);
  if(!regions)return {};
  return std::array<UiRect,5>{(*regions)[0],UiRect{},(*regions)[1],(*regions)[2],(*regions)[3]};
}
// Confirmation buttons use their own projected text transforms, not
// a screen-wide click or guessed half-screen split.
template<class Read>
std::optional<UiRect> ReadOriginalUiTextBox(uint32_t text,
    const UiMatrix& camera,Read& read) {
  const auto m=ReadUiMatrix(text,32,read);if(!m)return {};
  UiRect box{1,1,0,0};
  for(float x:{-0.5f,0.5f})for(float y:{-0.5f,0.5f}){
    const auto p=ProjectOriginalUiPoint(*m,camera,x,y);if(!p)return {};
    box.left=std::min(box.left,p->x);box.top=std::min(box.top,p->y);
    box.right=std::max(box.right,p->x);box.bottom=std::max(box.bottom,p->y);
  }
  if(box.left<0 || box.top<0 || box.right>1 || box.bottom>1 ||
     box.right-box.left<0.008f || box.bottom-box.top<0.005f)return {};
  return box;
}
template<size_t N>
std::optional<size_t> HitNativeUiRows(const std::array<UiRect,N>& rows,UiPoint p) noexcept {
  if(!std::isfinite(p.x) || !std::isfinite(p.y))return {};
  std::optional<size_t> hit;
  for(size_t i=0;i<N;++i)if(rows[i].Contains(p)) {
    if(hit)return {}; // never choose an ambiguous overlapping row
    hit=i;
  }
  return hit;
}
inline std::optional<UiPoint> NormalizeNativeUiPointer(double x,double y,
    double left,double top,double width,double height) noexcept {
  if(!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(left) ||
     !std::isfinite(top) || !std::isfinite(width) || !std::isfinite(height) ||
     width<=0 || height<=0 || x<left || y<top || x>=left+width || y>=top+height)return {};
  return UiPoint{static_cast<float>((x-left)/width),static_cast<float>((y-top)/height)};
}
} // namespace hulk::eor::ui
