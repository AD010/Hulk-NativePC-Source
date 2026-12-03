#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
namespace hulkpc {
enum class HudRectKind { None, Normalized, Clip };
enum class HudRectTopology { List, Strip, Fan };
inline HudRectKind OriginalHudRectVS(std::wstring_view sha) noexcept {
  if(sha==L"03b4f617f9af1c1f98d9b47c432ad64b744ffa784f3c89f1c443b2dec7e40b5d")return HudRectKind::Normalized;
  if(sha==L"dc36fe6f0b54be5625abea6feeef273096f1dd89ce23908dffab9138109993cb")return HudRectKind::Clip;
  return HudRectKind::None;
}
inline bool MatchesOriginalHudRectPS(HudRectKind kind,std::wstring_view sha) noexcept {
  return (kind==HudRectKind::Normalized && sha==L"8f68f0524742d1a07dcf7aa8ed4f029d40aa36219db4b07f51d148dba40b2032") ||
         (kind==HudRectKind::Clip && sha==L"23a115b4b170b491240e2bff65f501b3d0f4632e58118140ba4b4a1022012852");
}
// Only a small, planar, axis-aligned partial rectangle made of two triangles.
// Never shrink full-screen passes or full-width/height bars. Geometry is
// inspected, never edited. FLOAT3 has the D3D9 implicit w=1.
inline bool IsPartialHudRect(HudRectKind kind,HudRectTopology topology,
    const void* vertices,unsigned count,unsigned stride,unsigned offset,unsigned components,
    const void* indices=nullptr,unsigned indexBytes=0) noexcept {
  if(kind==HudRectKind::None || !vertices || count<4 || count>6 || stride>256 ||
     (components!=3 && components!=4) || offset>stride || components*4>stride-offset)return false;
  const unsigned n=topology==HudRectTopology::List?6:4;
  if((!indices && (count!=n || indexBytes)) || (indices && indexBytes!=2 && indexBytes!=4))return false;
  unsigned order[6]{};
  float xy[6][2]{};
  constexpr float eps=0.0001f;
  const float lo=kind==HudRectKind::Normalized?0.0f:-1.0f,hi=1.0f;
  float minX=hi,minY=hi,maxX=lo,maxY=lo,z=0;
  const auto* data=static_cast<const unsigned char*>(vertices);
  const auto* index=static_cast<const unsigned char*>(indices);
  for(unsigned i=0;i<n;++i) {
    uint32_t at=i;
    if(index && indexBytes==2){uint16_t v;std::memcpy(&v,index+2*i,2);at=v;}
    else if(index)std::memcpy(&at,index+4*i,4);
    if(at>=count)return false;
    float p[4]={0,0,0,1};std::memcpy(p,data+at*stride+offset,components*4);
    for(float v:p)if(!std::isfinite(v))return false;
    if(p[0]<lo-eps || p[0]>hi+eps || p[1]<lo-eps || p[1]>hi+eps ||
       std::abs(p[2])>1.0f || std::abs(p[3]-1.0f)>eps ||
       (i && std::abs(p[2]-z)>eps))return false;
    if(!i)z=p[2];
    xy[i][0]=p[0];xy[i][1]=p[1];
    minX=std::min(minX,p[0]);minY=std::min(minY,p[1]);
    maxX=std::max(maxX,p[0]);maxY=std::max(maxY,p[1]);
  }
  if(maxX-minX<=eps || maxY-minY<=eps ||
     maxX-minX>=hi-lo-2*eps || maxY-minY>=hi-lo-2*eps)return false;
  for(unsigned i=0;i<n;++i){
    const bool left=std::abs(xy[i][0]-minX)<=eps,right=std::abs(xy[i][0]-maxX)<=eps;
    const bool top=std::abs(xy[i][1]-minY)<=eps,bottom=std::abs(xy[i][1]-maxY)<=eps;
    if(left==right || top==bottom)return false;
    order[i]=(right?1u:0u)|(bottom?2u:0u);
  }
  const unsigned a=order[0],b=order[1],c=order[2];
  const unsigned d=topology==HudRectTopology::List?order[3]:topology==HudRectTopology::Strip?order[1]:order[0];
  const unsigned e=topology==HudRectTopology::List?order[4]:order[2];
  const unsigned f=topology==HudRectTopology::List?order[5]:order[3];
  if(a==b || a==c || b==c || d==e || d==f || e==f)return false;
  const unsigned t1=(1u<<a)|(1u<<b)|(1u<<c),t2=(1u<<d)|(1u<<e)|(1u<<f);
  // The shared edge must be one of the two diagonals, not an exterior edge.
  return (t1|t2)==15 && ((t1&t2)==6 || (t1&t2)==9);
}
}
