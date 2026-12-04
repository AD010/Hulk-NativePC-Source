#pragma once
#include <array>
#include <compare>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <vector>

namespace hulk::eor::gpu::rectlist {
enum class RectScalar : uint8_t { Float, SInt, UInt };
struct SmoothVarying {
  uint32_t location=0,width=0,component=0;
  // 0: interpolated, 1: original first input, 2: original last input.
  uint32_t flat_source=0;
  RectScalar scalar=RectScalar::Float;
  auto operator<=>(const SmoothVarying&) const = default;
};
using SmoothInterface=std::vector<SmoothVarying>;
// A trailing channel denotes the complete standalone ClipDistance array.
inline constexpr uint32_t kClipDistanceLocation=UINT32_MAX;
inline uint32_t RectClipDistanceCount(std::span<const SmoothVarying> varying) noexcept {
  return !varying.empty() && varying.back().location==kClipDistanceLocation?
      varying.back().width:0u;
}
// Permit exact disjoint component ranges, at most sixteen Xenos user
// locations, and a separately identified array of up to eight clip distances.
inline bool ValidSmoothInterface(std::span<const SmoothVarying> varying) noexcept {
  if(varying.size()>65u)return false;
  uint32_t locations=0;
  for(size_t i=0;i<varying.size();++i) {
    const auto& v=varying[i];
    if(v.scalar!=RectScalar::Float && (v.location==kClipDistanceLocation || !v.flat_source ||
        (v.scalar!=RectScalar::SInt && v.scalar!=RectScalar::UInt)))return false;
    if(v.location==kClipDistanceLocation) {
      if(i+1u!=varying.size() || v.component || v.flat_source || !v.width || v.width>8u)return false;
      continue;
    }
    if(v.location>=32u || !v.width || v.width>4u || v.component>4u-v.width || v.flat_source>2u)return false;
    if(i) {
      const auto& prev=varying[i-1];
      if(prev.location>v.location || (prev.location==v.location &&
          prev.component+prev.width>v.component))return false;
    }
    if(!i || varying[i-1].location!=v.location)++locations;
  }
  return locations<=16u;
}
// Engine-owned SPIR-V 1.0 post-VS stage. The caller supplies a reflected,
// exact VS->PS signature, including packed float channels and clip arrays.
// Opcodes and enumerants are from SPIRV-Headers unified1/spirv.hpp.
// No resources or original game bytecode are generated or modified.
inline std::vector<uint32_t> BuildSmoothRectangleSpirv(std::span<const SmoothVarying> varying) {
  if(!ValidSmoothInterface(varying))throw std::invalid_argument("Invalid RECTLIST smooth interface");
  using Words=std::vector<uint32_t>;
  Words head,annotations,decl,body;
  uint32_t bound=1u;
  const auto id=[&](){return bound++;};
  const auto emit=[](Words& out,uint32_t op,std::initializer_list<uint32_t> args) {
    out.push_back((uint32_t(args.size()+1u)<<16u)|op);
    out.insert(out.end(),args.begin(),args.end());
  };
  const auto type=[&](uint32_t op,std::initializer_list<uint32_t> args) {
    const auto r=id();decl.push_back((uint32_t(args.size()+2u)<<16u)|op);
    decl.push_back(r);decl.insert(decl.end(),args.begin(),args.end());return r;
  };
  const auto result=[&](Words& out,uint32_t op,uint32_t t,std::initializer_list<uint32_t> args) {
    const auto r=id();out.push_back((uint32_t(args.size()+3u)<<16u)|op);
    out.push_back(t);out.push_back(r);out.insert(out.end(),args.begin(),args.end());return r;
  };
  const auto math=[&](uint32_t op,uint32_t t,uint32_t a,uint32_t b) {
    const auto r=result(body,op,t,{a,b});emit(annotations,71u,{r,42u});return r;
  };
  const auto main=id();
  const auto tv=type(19u,{}),tb=type(20u,{}),tu=type(21u,{32u,0u}),tf=type(22u,{32u});
  const auto fn=type(33u,{tv});
  std::array<uint32_t,4> constants{};
  for(uint32_t i=0;i<4u;++i)constants[i]=result(decl,43u,tu,{i});
  struct ChannelTypes {uint32_t value=0,input_array=0,input_value=0,output=0;};
  std::array<std::array<ChannelTypes,5>,3> types{};
  uint32_t signed_type=0;
  const auto get_types=[&](uint32_t width,RectScalar scalar) -> const ChannelTypes& {
    auto& t=types[static_cast<size_t>(scalar)][width];
    if(!t.value) {
      uint32_t element=tf;
      if(scalar==RectScalar::UInt)element=tu;
      if(scalar==RectScalar::SInt) {
        if(!signed_type)signed_type=type(21u,{32u,1u});
        element=signed_type;
      }
      t.value=width==1u?element:type(23u,{element,width});
      const auto array=type(28u,{t.value,constants[3]});
      t.input_array=type(32u,{1u,array});
      t.input_value=type(32u,{1u,t.value});
      t.output=type(32u,{3u,t.value});
    }
    return t;
  };
  struct Channel {uint32_t value,input_value,input,output,clips=0,flat_source=0;};
  std::vector<Channel> channels;
  const auto channel=[&](uint32_t width,uint32_t decoration,uint32_t value,
      uint32_t component=0u,uint32_t clips=0u,uint32_t flat_source=0u,RectScalar scalar=RectScalar::Float) {
    ChannelTypes t{};
    if(clips) {
      const auto length=clips<constants.size()?constants[clips]:result(decl,43u,tu,{clips});
      t.value=type(28u,{tf,length});
      const auto array=type(28u,{t.value,constants[3]});
      t.input_array=type(32u,{1u,array});
      t.input_value=type(32u,{1u,t.value});
      t.output=type(32u,{3u,t.value});
    } else t=get_types(width,scalar);
    const auto in=result(decl,59u,t.input_array,{1u});
    const auto out=result(decl,59u,t.output,{3u});
    emit(annotations,71u,{in,decoration,value});
    emit(annotations,71u,{out,decoration,value});
    if(component) {
      emit(annotations,71u,{in,31u,component});
      emit(annotations,71u,{out,31u,component});
    }
    if(flat_source)emit(annotations,71u,{out,14u}); // Flat
    channels.push_back({t.value,t.input_value,in,out,clips,flat_source});
  };
  channel(4u,11u,0u); // BuiltIn Position
  for(const auto& v:varying) {
    if(v.location==kClipDistanceLocation)channel(0u,11u,3u,0u,v.width);
    else channel(v.width,30u,v.location,v.component,0u,v.flat_source,v.scalar);
  }
  emit(head,17u,{1u});emit(head,17u,{2u}); // Shader, Geometry
  if(RectClipDistanceCount(varying))emit(head,17u,{32u}); // ClipDistance
  emit(head,14u,{0u,1u}); // Logical GLSL450
  head.push_back((uint32_t(5u+channels.size()*2u)<<16u)|15u);
  head.insert(head.end(),{3u,main,0x6e69616du,0u}); // Geometry, main
  for(const auto& c:channels)head.insert(head.end(),{c.input,c.output});
  emit(head,16u,{main,22u}); // Triangles
  emit(head,16u,{main,29u}); // OutputTriangleStrip
  emit(head,16u,{main,26u,4u}); // OutputVertices
  emit(head,16u,{main,0u,1u}); // Invocations
  // Required by pinned Diligent SPIR-V reflection for every RECTLIST variant.
  // Preserve the generated location-based non-HLSL interface.
  emit(head,3u,{2u,450u}); // OpSource GLSL 450
  emit(body,54u,{tv,main,0u,fn});emit(body,248u,{id()});
  const auto load=[&](const Channel& c,uint32_t index) {
    const auto ptr=result(body,65u,c.input_value,{c.input,index});
    return result(body,61u,c.value,{ptr});
  };
  std::array<std::array<uint32_t,2>,3> xy{};
  for(uint32_t i=0;i<3u;++i) {
    const auto p=load(channels.front(),constants[i]);
    for(uint32_t k=0;k<2u;++k)xy[i][k]=result(body,81u,tf,{p,k});
  }
  std::array<uint32_t,3> lengths{},diagonal{},side{};
  for(uint32_t i=0;i<3u;++i) {
    const auto dx=result(body,182u,tb,{xy[(i+2u)%3u][0],xy[(i+1u)%3u][0]});
    const auto dy=result(body,182u,tb,{xy[(i+2u)%3u][1],xy[(i+1u)%3u][1]});
    diagonal[i]=result(body,167u,tb,{dx,dy});
    side[i]=result(body,165u,tb,{dx,dy});
    const auto x=math(131u,tf,xy[(i+2u)%3u][0],xy[(i+1u)%3u][0]);
    const auto y=math(131u,tf,xy[(i+2u)%3u][1],xy[(i+1u)%3u][1]);
    const auto xx=math(133u,tf,x,x),yy=math(133u,tf,y,y);
    lengths[i]=math(129u,tf,xx,yy);
  }
  const auto gt01=result(body,186u,tb,{lengths[0],lengths[1]});
  const auto gt02=result(body,186u,tb,{lengths[0],lengths[2]});
  const auto first0=result(body,167u,tb,{gt01,gt02});
  const auto first1=result(body,186u,tb,{lengths[1],lengths[2]});
  // A true axis-aligned rectangle has one edge with both coordinates
  // different and two edges with exactly one different. This establishes
  // the geometric diagonal without rounded squared-length comparisons.
  // For all other shapes retain the reference longest-edge/tie rule.
  std::array<uint32_t,3> axis{};
  for(uint32_t i=0;i<3u;++i) {
    const auto sides=result(body,167u,tb,{side[(i+1u)%3u],side[(i+2u)%3u]});
    axis[i]=result(body,167u,tb,{diagonal[i],sides});
  }
  std::array<uint32_t,3> order{};
  for(uint32_t i=0;i<3u;++i) {
    const auto alt=result(body,169u,tu,{first1,constants[(i+1u)%3u],constants[(i+2u)%3u]});
    auto selected=result(body,169u,tu,{first0,constants[i],alt});
    for(uint32_t j=0;j<3u;++j)
      selected=result(body,169u,tu,{axis[j],constants[(i+j)%3u],selected});
    order[i]=selected;
  }
  // Position and ALL consumed smooth exports use the same original order.
  // Reissue every output store before every EmitVertex: outputs become
  // undefined after emission. No extrapolation in the pre-VS vertex stream.
  std::vector<std::array<uint32_t,4>> values;
  for(const auto& c:channels) {
    std::array<uint32_t,4> v{};
    if(c.flat_source) {
      // Use the original input order, never the rotated strip order. Both
      // generated triangles receive the same value regardless of host provoking mode.
      v.fill(load(c,constants[c.flat_source==2u?2u:0u]));
      values.push_back(v);
      continue;
    }
    for(uint32_t i=0;i<3u;++i)v[i]=load(c,order[i]);
    if(c.clips) {
      // Arrays are not legal operands of OpFAdd/FSub. Complete each
      // original float separately, then reassemble the exact array.
      v[3]=v[2];
      for(uint32_t j=0;j<c.clips;++j) {
        const auto a=result(body,81u,tf,{v[0],j});
        const auto b=result(body,81u,tf,{v[1],j});
        const auto c2=result(body,81u,tf,{v[2],j});
        const auto delta=math(131u,tf,b,a);
        const auto value=math(129u,tf,delta,c2);
        v[3]=result(body,82u,c.value,{value,v[3],j});
      }
    } else {
      const auto delta=math(131u,c.value,v[1],v[0]);
      v[3]=math(129u,c.value,delta,v[2]);
    }
    values.push_back(v);
  }
  for(uint32_t i=0;i<4u;++i) {
    for(size_t j=0;j<channels.size();++j)emit(body,62u,{channels[j].output,values[j][i]});
    emit(body,218u,{});
  }
  emit(body,219u,{});emit(body,253u,{});emit(body,56u,{});
  Words out{0x07230203u,0x00010000u,0u,bound,0u};
  for(const auto* section:{&head,&annotations,&decl,&body})
    out.insert(out.end(),section->begin(),section->end());
  return out;
}
} // namespace hulk::eor::gpu::rectlist
