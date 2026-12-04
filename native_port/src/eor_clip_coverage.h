#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::native {
// A two-triangle rectangle may extend past the clip volume. Use exact
// homogeneous cross-products for the four outer edges, not a tolerance
// on NDC corners. Products of binary32 inputs fit exactly in binary64.
// Check both triangles independently and require the shared diagonal.
inline bool CoversOriginalFullscreenRectangle(
    std::span<const std::array<float,4>> vertices,
    std::span<const uint32_t> indices) noexcept {
  if(indices.size()!=6u)return false;
  std::array<const std::array<float,4>*,4> corners{};
  std::array<unsigned,2> masks{};
  for(std::size_t i=0;i<6u;++i) {
    if(indices[i]>=vertices.size())return false;
    const auto& v=vertices[indices[i]];
    if(!std::isfinite(v[0]) || !std::isfinite(v[1]) ||
       !std::isfinite(v[2]) || !std::isfinite(v[3]) ||
       v[3]<=0.f || v[2]<0.f || v[2]>v[3] ||
       std::abs(v[0])<v[3] || std::abs(v[1])<v[3])return false;
    const unsigned c=(v[0]>0.f?1u:0u)|(v[1]>0.f?2u:0u);
    const auto same=[](const auto& p,const auto& q,unsigned axis) noexcept {
      return double(p[axis])*double(q[3])==double(q[axis])*double(p[3]);
    };
    if(corners[c] && (!same(*corners[c],v,0u) || !same(*corners[c],v,1u)))return false;
    corners[c]=&v;
    if(masks[i/3u]&(1u<<c))return false;
    masks[i/3u]|=1u<<c;
  }
  const auto shared=masks[0]&masks[1];
  if((masks[0]|masks[1])!=15u || (shared!=9u && shared!=6u))return false;
  const auto same=[&](unsigned p,unsigned q,unsigned axis) noexcept {
    return double((*corners[p])[axis])*double((*corners[q])[3])==
           double((*corners[q])[axis])*double((*corners[p])[3]);
  };
  return same(0u,2u,0u) && same(1u,3u,0u) &&
         same(0u,1u,1u) && same(2u,3u,1u);
}
// Conservative proof for a single oversized triangle covering the
// entire NDC square. Each vertex may have its own positive homogeneous W.
// No approximate comparison or shader-name classification is permitted.
inline bool CoversOriginalFullscreenTriangle(
    std::span<const std::array<float,4>> vertices,
    std::span<const uint32_t> indices) noexcept {
  if(indices.size()!=3u)return false;
  std::array<const std::array<float,4>*,3> positions{};
  for(std::size_t i=0;i<positions.size();++i) {
    if(indices[i]>=vertices.size())return false;
    const auto& v=vertices[indices[i]];
    if(!std::isfinite(v[0]) || !std::isfinite(v[1]) ||
       !std::isfinite(v[2]) || !std::isfinite(v[3]) ||
       v[3]<=0.f || v[2]<0.f || v[2]>v[3])return false;
    positions[i]=&v;
  }
  for(std::size_t i=0;i<positions.size();++i) {
    const auto& corner=*positions[i];
    const double w=corner[3];
    if(std::abs(double(corner[0]))!=w || std::abs(double(corner[1]))!=w)continue;
    const double sx=corner[0]>0.f?1.0:-1.0;
    const double sy=corner[1]>0.f?1.0:-1.0;
    const auto horizontal=[&](const std::array<float,4>& p) noexcept {
      return double(p[1])==sy*double(p[3]) &&
             -sx*double(p[0])>=3.0*double(p[3]);
    };
    const auto vertical=[&](const std::array<float,4>& p) noexcept {
      return double(p[0])==sx*double(p[3]) &&
             -sy*double(p[1])>=3.0*double(p[3]);
    };
    const auto& a=*positions[(i+1u)%3u];
    const auto& b=*positions[(i+2u)%3u];
    if((horizontal(a) && vertical(b)) || (vertical(a) && horizontal(b)))return true;
  }
  // Noncanonical oversized triangles: after positive homogeneous divide,
  // all four NDC corners must be strictly inside every oriented edge.
  // Bound the input and insist on a margin to avoid authorizing coverage
  // from rounding, degeneracy, or a corner that merely touches an edge.
  std::array<std::array<double,2>,3> ndc{};
  for(std::size_t i=0;i<3;++i) {
    const auto& v=*positions[i];
    if(v[3]<0.0001f || v[3]>10000.f)return false;
    for(std::size_t axis=0;axis<2;++axis) {
      ndc[i][axis]=double(v[axis])/v[3];
      if(std::abs(ndc[i][axis])>16.0)return false;
    }
  }
  for(std::size_t i=0;i<3;++i) {
    const auto& a=ndc[i];const auto& b=ndc[(i+1u)%3u];
    const auto& c=ndc[(i+2u)%3u];
    const double dx=b[0]-a[0],dy=b[1]-a[1];
    const double edge_size=std::abs(dx)+std::abs(dy);
    const double margin=edge_size/1024.0;
    const auto edge=[&](double x,double y) noexcept {
      return dx*(y-a[1])-dy*(x-a[0]);
    };
    const double orientation=edge(c[0],c[1]);
    if(edge_size==0.0 || std::abs(orientation)<=margin)return false;
    for(double x:{-1.0,1.0})for(double y:{-1.0,1.0}) {
      const double side=edge(x,y);
      if((orientation>0.0 ? side : -side)<=margin)return false;
    }
  }
  return true;
}
// Validation and visibility are different facts. A draw in an
// authenticated pixel-space projection may be wholly outside its canvas
// during menu animation. Do not reinterpret it as a 3D camera draw.
// This helper alone does not establish shader or projection identity.
inline bool ValidOriginalPixelSpaceCanvasGeometry(
    std::span<const std::array<float,4>> vertices,
    std::span<const uint32_t> indices,uint32_t width,uint32_t height,
    bool* vertex_inside=nullptr) noexcept {
  if(vertex_inside)*vertex_inside=false;
  if(!width || !height || width>16384u || height>16384u ||
     indices.empty() || indices.size()%3u)return false;
  bool inside=false;
  for(const auto index:indices) {
    if(index>=vertices.size())return false;
    const auto& p=vertices[index];
    if(!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) ||
       p[3]!=1.f || std::abs(p[0])>4.0*width || std::abs(p[1])>4.0*height)return false;
    inside|=p[0]>=0.f && double(p[0])<=width &&
            p[1]>=0.f && double(p[1])<=height;
  }
  if(vertex_inside)*vertex_inside=inside;
  return true;
}
// A verified pixel-space orthographic UI pass may use triangles clipped
// by the canvas even when no referenced vertex lies inside that canvas.
// Validate every referenced position first, then test triangle/rectangle
// overlap. This is not a full-coverage or shader-identity proof.
inline bool IntersectsOriginalPixelSpaceCanvas(
    std::span<const std::array<float,4>> vertices,
    std::span<const uint32_t> indices,uint32_t width,uint32_t height) noexcept {
  bool vertex_inside=false;
  if(!ValidOriginalPixelSpaceCanvasGeometry(vertices,indices,width,height,&vertex_inside))
    return false;
  if(vertex_inside)return true;
  for(std::size_t i=0;i<indices.size();i+=3u) {
    const auto& a=vertices[indices[i]];
    const auto& b=vertices[indices[i+1u]];
    const auto& c=vertices[indices[i+2u]];
    if(std::max({a[0],b[0],c[0]})<0.f || std::min({a[0],b[0],c[0]})>double(width) ||
       std::max({a[1],b[1],c[1]})<0.f || std::min({a[1],b[1],c[1]})>double(height))continue;
    const auto separated=[&](const auto& p,const auto& q) noexcept {
      const double nx=double(p[1])-q[1],ny=double(q[0])-p[0];
      const auto dot=[&](const auto& v) noexcept {return nx*v[0]+ny*v[1];};
      const double pa=dot(a),pb=dot(b),pc=dot(c);
      const double x=nx*width,y=ny*height;
      return std::max({pa,pb,pc})<std::min(0.0,x)+std::min(0.0,y) ||
             std::min({pa,pb,pc})>std::max(0.0,x)+std::max(0.0,y);
    };
    if(!separated(a,b) && !separated(b,c) && !separated(c,a))return true;
  }
  return false;
}
} // namespace hulk::eor::native
