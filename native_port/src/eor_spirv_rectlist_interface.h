#pragma once
#include "eor_rectlist_spirv_builder.h"
#include <map>
#include <optional>
#include <set>
#include <span>
namespace hulk::eor::aot {
using gpu::rectlist::RectScalar;
struct RectStageChannel {
  uint32_t width;
  RectScalar scalar;
  bool operator==(const RectStageChannel&) const=default;
};
struct RectStageInterface {
  std::map<std::pair<uint32_t,uint32_t>,RectStageChannel> smooth;
  std::set<std::pair<uint32_t,uint32_t>> flat;
  uint32_t clip_count=0;
  bool sample=false,front_facing=false;
  std::vector<uint32_t> perspective_inputs;
};
// Reflect the actual standalone stage variables. A fragment FragCoord is
// raster-generated, not a varying. PointSize is irrelevant for triangles.
// Float NoPerspective/Centroid are consumed by the original fragment stage;
// they do not alter the values emitted by a pre-rasterization stage.
// Exact packed float ranges and standalone clip arrays are reflected.
// Float Flat and Sample are tracked. FrontFacing is raster-generated.
// Integer fragment channels must be Flat and retain their exact signedness.
inline std::optional<RectStageInterface> InspectRectStageInterface(
    std::span<const uint32_t> words,uint32_t model) {
  if((model!=0u && model!=4u) || words.size()<5u ||
     words[0]!=0x07230203u || !words[3])return {};
  struct Variable {uint32_t type,storage;};
  std::map<uint32_t,Variable> variables,pointers;
  std::map<uint32_t,std::pair<uint32_t,uint32_t>> vectors,arrays,constants;
  std::map<uint32_t,uint32_t> builtins,locations,components_at;
  std::set<uint32_t> entry,float32,int32,bool_types,unsupported,interpolated,flat,sample;
  std::set<uint32_t> signed_int,no_perspective;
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
    } else if(op==20u) {
      if(n!=2u || !bool_types.insert(w[1]).second)return {};
    } else if(op==21u) {
      if(n!=4u || w[3]>1u)return {};
      if(w[2]==32u && !int32.insert(w[1]).second)return {};
      if(w[2]==32u && w[3])signed_int.insert(w[1]);
    } else if(op==22u) {
      if(n!=3u)return {};
      if(w[2]==32u && !float32.insert(w[1]).second)return {};
    } else if(op==23u) {
      if(n!=4u || !vectors.emplace(w[1],std::pair{w[2],w[3]}).second)return {};
    } else if(op==28u) {
      if(n!=4u || !arrays.emplace(w[1],std::pair{w[2],w[3]}).second)return {};
    } else if(op==43u && n==4u) {
      if(!constants.emplace(w[2],std::pair{w[1],w[3]}).second)return {};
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
        if(n!=4u || w[3]>3u || !components_at.emplace(w[1],w[3]).second)return {};
      } else if(w[2]==14u || w[2]==17u) {
        if(n!=3u || !(w[2]==14u?flat:sample).insert(w[1]).second)return {};
      } else if(w[2]==13u || w[2]==16u) {
        if(n!=3u)return {};
        if(w[2]==13u && !no_perspective.insert(w[1]).second)return {};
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
  const auto channel_type=[&](const Variable& var)->std::optional<RectStageChannel> {
    const auto ptr=pointers.find(var.type);
    if(ptr==pointers.end() || ptr->second.storage!=var.storage)return {};
    uint32_t scalar=ptr->second.type,width=1;
    if(const auto vec=vectors.find(scalar);vec!=vectors.end()) {
      scalar=vec->second.first;width=vec->second.second;
      if(width<2u || width>4u)return {};
    }
    if(float32.contains(scalar))return RectStageChannel{width,RectScalar::Float};
    if(!int32.contains(scalar))return {};
    return RectStageChannel{width,signed_int.contains(scalar)?RectScalar::SInt:RectScalar::UInt};
  };
  const auto clip_width=[&](const Variable& var)->uint32_t {
    const auto ptr=pointers.find(var.type);
    if(ptr==pointers.end() || ptr->second.storage!=var.storage)return 0u;
    const auto array=arrays.find(ptr->second.type);
    if(array==arrays.end() || !float32.contains(array->second.first))return 0u;
    const auto len=constants.find(array->second.second);
    if(len==constants.end() || !int32.contains(len->second.first) ||
       len->second.second<1u || len->second.second>8u)return 0u;
    return len->second.second;
  };
  RectStageInterface result;
  std::map<uint32_t,uint32_t> occupied;
  unsigned position=0,point_size=0;
  for(const auto& [ident,var]:variables) {
    if(var.storage!=(model==0u?3u:1u))continue;
    if(!entry.contains(ident) || unsupported.contains(ident))return {};
    if(const auto b=builtins.find(ident);b!=builtins.end() && b->second==3u) {
      if(locations.contains(ident) || components_at.contains(ident) ||
         interpolated.contains(ident) || flat.contains(ident) || sample.contains(ident) || result.clip_count)return {};
      result.clip_count=clip_width(var);
      if(!result.clip_count)return {};
      continue;
    }
    if(const auto b=builtins.find(ident);b!=builtins.end() && model==4u && b->second==17u) {
      const auto ptr=pointers.find(var.type);
      if(result.front_facing || locations.contains(ident) || components_at.contains(ident) ||
         interpolated.contains(ident) || sample.contains(ident) || ptr==pointers.end() ||
         ptr->second.storage!=1u || !bool_types.contains(ptr->second.type))return {};
      result.front_facing=true;
      continue;
    }
    const auto channel=channel_type(var);
    if(!channel)return {};
    const auto components=channel->width;
    if(const auto b=builtins.find(ident);b!=builtins.end()) {
      if(locations.contains(ident) || components_at.contains(ident) || interpolated.contains(ident) || flat.contains(ident) || sample.contains(ident))return {};
      if(channel->scalar!=RectScalar::Float)return {};
      if(model==0u && b->second==1u) {
        if(components!=1u || ++point_size!=1u)return {};
        continue;
      }
      if(components!=4u || b->second!=(model==0u?0u:15u) || ++position!=1u)return {};
    } else {
      if(model==4u && channel->scalar!=RectScalar::Float && !flat.contains(ident))return {};
      const auto location=locations.find(ident);
      const auto start=components_at.find(ident);
      const uint32_t component=start==components_at.end()?0u:start->second;
      if(location==locations.end() || location->second>=32u || component>4u-components)return {};
      const uint32_t mask=((1u<<components)-1u)<<component;
      auto& used=occupied[location->second];
      if(used&mask || !result.smooth.emplace(std::pair{location->second,component},*channel).second)return {};
      used|=mask;
      if(flat.contains(ident)) {
        if(no_perspective.contains(ident))return {};
        result.flat.insert({location->second,component});
      } else if(model==4u && !no_perspective.contains(ident)) {
        result.perspective_inputs.push_back(ident);
      }
      if(sample.contains(ident))result.sample=true;
    }
  }
  if(model==0u && position!=1u)return {};
  return result;
}
// Vulkan takes the interpolation mode from the fragment input. The GS must
// still emit the unmodified post-VS values. Keep Flat, builtins, Sample and
// Centroid intact. Specializations retain the module's IDs and entry point.
inline std::optional<std::vector<uint32_t>> RectDisablePerspectiveInterpolation(
    std::span<const uint32_t> words) {
  const auto stage=InspectRectStageInterface(words,4u);
  if(!stage)return {};
  if(stage->perspective_inputs.empty())return std::vector<uint32_t>(words.begin(),words.end());
  for(size_t i=5;i<words.size();i+=words[i]>>16u) {
    const auto op=words[i]&65535u;
    if(op<19u || op>39u)continue;
    std::vector<uint32_t> result(words.begin(),words.begin()+i);
    for(auto input:stage->perspective_inputs)result.insert(result.end(),{0x00030047u,input,13u});
    result.insert(result.end(),words.begin()+i,words.end());
    return result;
  }
  return {};
}
inline std::optional<gpu::rectlist::SmoothInterface> ResolveRectSmoothInterface(
    std::span<const uint32_t> vs,std::span<const uint32_t> ps,
    uint32_t flat_source=0u,bool allow_sample=false,bool allow_front_facing=false) {
  const auto vertex=InspectRectStageInterface(vs,0u);
  const auto pixel=InspectRectStageInterface(ps,4u);
  if(!vertex || !pixel || flat_source>2u || (pixel->sample && !allow_sample) ||
     (pixel->front_facing && !allow_front_facing))return {};
  gpu::rectlist::SmoothInterface out;
  for(const auto& [location,channel]:pixel->smooth) {
    const auto src=vertex->smooth.find(location);
    if(src==vertex->smooth.end() || src->second!=channel)return {};
    const bool is_flat=pixel->flat.contains(location);
    if(is_flat && !flat_source)return {};
    out.push_back({location.first,channel.width,location.second,is_flat?flat_source:0u,channel.scalar});
  }
  if(pixel->clip_count && pixel->clip_count!=vertex->clip_count)return {};
  // Raster clipping consumes these exports even if the PS does not.
  if(vertex->clip_count)out.push_back({gpu::rectlist::kClipDistanceLocation,vertex->clip_count});
  if(!gpu::rectlist::ValidSmoothInterface(out))return {};
  return out;
}
// With no fragment shader, the position output reaches the triangle
// rasterizer, along with any actual clip exports. User interpolators and
// point size have no consumers. Do not discard a clip-distance array.
inline std::optional<gpu::rectlist::SmoothInterface> ResolveRectVertexOnlyInterface(
    std::span<const uint32_t> vs) {
  const auto vertex=InspectRectStageInterface(vs,0u);
  if(!vertex)return {};
  gpu::rectlist::SmoothInterface out;
  if(vertex->clip_count)out.push_back({gpu::rectlist::kClipDistanceLocation,vertex->clip_count});
  return out;
}
} // namespace hulk::eor::aot
