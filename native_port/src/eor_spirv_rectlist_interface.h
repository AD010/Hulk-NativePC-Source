#pragma once
#include "eor_rectlist_spirv_builder.h"
#include <map>
#include <optional>
#include <set>
#include <span>
namespace hulk::eor::aot {
struct RectStageInterface {
  std::map<uint32_t,uint32_t> smooth;
};
// Reflect the actual standalone stage variables. A fragment FragCoord is
// raster-generated, not a varying. PointSize is irrelevant for triangles.
// Float NoPerspective/Centroid are consumed by the original fragment stage;
// they do not alter the values emitted by a pre-rasterization stage.
// Flat, Sample, component packing, clip arrays and structs remain gated.
inline std::optional<RectStageInterface> InspectRectStageInterface(
    std::span<const uint32_t> words,uint32_t model) {
  if((model!=0u && model!=4u) || words.size()<5u ||
     words[0]!=0x07230203u || !words[3])return {};
  struct Variable {uint32_t type,storage;};
  std::map<uint32_t,Variable> variables,pointers;
  std::map<uint32_t,std::pair<uint32_t,uint32_t>> vectors;
  std::map<uint32_t,uint32_t> builtins,locations;
  std::set<uint32_t> entry,float32,unsupported,interpolated;
  bool found=false;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return {};
    const auto w=words.subspan(i,n);i+=n;
    if(op==15u) {
      if(found || n<5u || w[1]!=model || !w[2] || w[2]>=words[3] ||
         w[3]!=0x6e69616du || w[4]!=0u)return {};
      found=true;
      for(size_t j=5;j<n;++j)
        if(!w[j] || w[j]>=words[3] || !entry.insert(w[j]).second)return {};
    } else if(op==22u) {
      if(n!=3u)return {};
      if(w[2]==32u && !float32.insert(w[1]).second)return {};
    } else if(op==23u) {
      if(n!=4u || !vectors.emplace(w[1],std::pair{w[2],w[3]}).second)return {};
    } else if(op==32u) {
      if(n!=4u || !pointers.emplace(w[1],Variable{w[3],w[2]}).second)return {};
    } else if(op==59u) {
      if(n<4u || !w[2] || w[2]>=words[3] ||
         !variables.emplace(w[2],Variable{w[1],w[3]}).second)return {};
    } else if(op==71u) {
      if(n<3u)return {};
      if(w[2]==11u || w[2]==30u) {
        if(n!=4u)return {};
        auto& map=w[2]==11u?builtins:locations;
        if(!map.emplace(w[1],w[3]).second)return {};
      } else if(w[2]==31u) {
        if(n!=4u || w[3]!=0u)unsupported.insert(w[1]);
      } else if(w[2]==13u || w[2]==16u) {
        if(n!=3u)return {};
        interpolated.insert(w[1]);
      } else if(w[2]!=0u)unsupported.insert(w[1]); // RelaxedPrecision only
    } else if(op==72u) {
      if(n<4u || (w[3]>=11u && w[3]<=18u) || w[3]==29u || w[3]==30u || w[3]==31u)return {};
    } else if(op==73u || op==74u || op==75u || op==332u) {
      return {}; // Group and ID decorations need separate reflection.
    }
  }
  if(!found)return {};
  for(auto ident:entry)if(!variables.contains(ident))return {};
  const auto width=[&](const Variable& var)->uint32_t {
    const auto ptr=pointers.find(var.type);
    if(ptr==pointers.end() || ptr->second.storage!=var.storage)return 0u;
    const auto t=ptr->second.type;
    if(float32.contains(t))return 1u;
    const auto vec=vectors.find(t);
    return vec!=vectors.end() && float32.contains(vec->second.first) &&
        vec->second.second>=2u && vec->second.second<=4u ? vec->second.second:0u;
  };
  RectStageInterface result;
  unsigned position=0,point_size=0;
  for(const auto& [ident,var]:variables) {
    if(var.storage!=(model==0u?3u:1u))continue;
    if(!entry.contains(ident) || unsupported.contains(ident))return {};
    const auto components=width(var);
    if(!components)return {};
    if(const auto b=builtins.find(ident);b!=builtins.end()) {
      if(locations.contains(ident) || interpolated.contains(ident))return {};
      if(model==0u && b->second==1u) {
        if(components!=1u || ++point_size!=1u)return {};
        continue;
      }
      if(components!=4u || b->second!=(model==0u?0u:15u) || ++position!=1u)return {};
    } else {
      const auto location=locations.find(ident);
      if(location==locations.end() || location->second>=32u ||
         !result.smooth.emplace(location->second,components).second)return {};
    }
  }
  if(model==0u && position!=1u)return {};
  return result;
}
inline std::optional<gpu::rectlist::SmoothInterface> ResolveRectSmoothInterface(
    std::span<const uint32_t> vs,std::span<const uint32_t> ps) {
  const auto vertex=InspectRectStageInterface(vs,0u);
  const auto pixel=InspectRectStageInterface(ps,4u);
  if(!vertex || !pixel)return {};
  gpu::rectlist::SmoothInterface out;
  for(const auto& [location,width]:pixel->smooth) {
    const auto src=vertex->smooth.find(location);
    if(src==vertex->smooth.end() || src->second!=width)return {};
    out.push_back({location,width});
  }
  if(!gpu::rectlist::ValidSmoothInterface(out))return {};
  return out;
}
// With no fragment shader, only the position output reaches the triangle
// rasterizer. User interpolators and point size have no consumers. Reject
// every other built-in until the geometry stage preserves its semantics.
inline std::optional<gpu::rectlist::SmoothInterface> ResolveRectVertexOnlyInterface(
    std::span<const uint32_t> vs) {
  if(!InspectRectStageInterface(vs,0u))return {};
  return gpu::rectlist::SmoothInterface{};
}
} // namespace hulk::eor::aot
