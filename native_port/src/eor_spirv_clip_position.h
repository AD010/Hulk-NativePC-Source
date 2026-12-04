#pragma once
#include "eor_spirv_literal_string.h"
// Prove that the original scalar VS preserves the input clip-space X,Y,W.
// The shared half-pixel vector is exactly zero in the host native ABI.
#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>
namespace hulk::eor::aot {
inline bool ScalarPreservesClipXYW(std::span<const uint32_t> words,bool require_inside_depth=false,
    bool input_w_is_one=false,bool* depth_requires_w_at_least_one=nullptr) {
  if(depth_requires_w_at_least_one)*depth_requires_w_at_least_one=true;
  if(words.size()<5 || words[0]!=0x07230203u)return false;
  enum Lane : uint8_t { Unknown=0, X,Y,Z,W,Zero,One,UnitInterval,DepthInterval };
  // Conditional depth proof: the caller verifies finite input Z in
  // [0,W] and finite W>=1 (or exactly one for constant-W programs).
  // A bounded lane is never interchangeable with an exact X/Y/W lane.
  const auto bounded=[](Lane v) {return v==Z || v==W || v==Zero ||
      v==One || v==UnitInterval || v==DepthInterval;};
  const auto unit=[](Lane v) {return v==Zero || v==One || v==UnitInterval;};
  const auto merge=[&](Lane a,Lane b) {
    if(a==b)return a;
    if(!require_inside_depth)return Unknown;
    if(unit(a) && unit(b))return UnitInterval;
    return bounded(a) && bounded(b)?DepthInterval:Unknown;
  };
  using Value=std::vector<Lane>;
  std::map<uint32_t,uint32_t> widths,constants,locations,storage,types;
  std::map<uint32_t,std::string> names;
  uint32_t position=0,input=0,shared=0,glsl=0,fp=0;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16,op=words[i]&65535u;
    if(!n || n>words.size()-i)return false;
    auto w=words.subspan(i,n);i+=n;
    if(op==5 || op==11) {
      if(n<3)return false;
      const auto name=DecodeTerminalSpirvString(w.subspan(2));
      if(!name)return false;
      if(op==5)names[w[1]]=*name;
      else if(*name=="GLSL.std.450")glsl=w[1];
    }
    else if(op==22 && n==3 && w[2]==32){fp=w[1];widths[fp]=1;}
    else if(op==23 && n==4 && w[2]==fp && w[3]<=4)widths[w[1]]=w[3];
    else if(op==32 && n==4)types[w[1]]=w[3];
    else if(op==43 && n==4)constants[w[2]]=w[3];
    else if(op==59 && n>=4){storage[w[2]]=w[3];types[w[2]]=w[1];}
    else if(op==71 && n==4 && w[2]==30)locations[w[1]]=w[3];
    else if(op==71 && n==4 && w[2]==11 && w[3]==0){if(position)return false;position=w[1];}
  }
  for(const auto& [id,slot]:locations)if(slot==0 && storage[id]==1 && names[id]=="in.var.ATTRIB0") {
    if(input)return false;
    input=id;
  }
  for(const auto& [id,nm]:names)if(nm=="HulkSharedConstants" && storage[id]==2){if(shared)return false;shared=id;}
  if(!input || !position || storage[position]!=3 || widths[types[types[position]]]!=4)return false;
  // DXC may emit float2/float3 screen positions and explicitly construct
  // float4 clip output. Only the live unit-W proof may admit those
  // declarations; the static fullscreen-overwrite proof stays unchanged.
  const auto input_width=widths[types[types[input]]];
  if(input_width!=4u && (!input_w_is_one || input_width<2u || input_width>3u))return false;
  std::map<uint32_t,Value> values;
  std::map<uint32_t,uint32_t> shared_member,result_widths;
  auto get=[&](uint32_t id)->Value {
    if(const auto it=values.find(id);it!=values.end())return it->second;
    if(const auto it=result_widths.find(id);it!=result_widths.end())
      return Value(it->second,Unknown);
    return {};
  };
  auto put=[&](uint32_t id,uint32_t type,Value v){
    const auto n=widths[type];if(n && n==v.size())values[id]=std::move(v);
  };
  unsigned position_stores=0;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16,op=words[i]&65535u;auto w=words.subspan(i,n);i+=n;
    // Track result widths only for instructions with a verified typed
    // result operand. Unknown values still occupy their REAL lane count;
    // a float2 and float4 cannot be treated as equal-width shuffle inputs.
    const bool typed_result=op==1u || op==12u || op==43u || op==44u ||
        op==46u || op==61u || (op>=77u && op<=83u) ||
        (op>=109u && op<=124u) || (op>=126u && op<=148u) ||
        op==169u || op==245u;
    if(typed_result && n>=3u) {
      const auto width=widths.find(w[1]);
      if(width!=widths.end() && width->second)result_widths[w[2]]=width->second;
    }
    if(op==43 && n==4 && w[1]==fp)put(w[2],w[1],{w[3]==0u || w[3]==0x80000000u?Zero:w[3]==0x3f800000u?One:(require_inside_depth && w[3]<0x3f800000u)?UnitInterval:Unknown});
    else if(op==44 && n>=4) {Value v;for(size_t j=3;j<n;++j){auto a=get(w[j]);if(a.size()!=1){v.clear();break;}v.push_back(a[0]);}put(w[2],w[1],v);}
    // SPIR-V permits constructing a vector from scalars and smaller
    // vectors. Keep the exact lane provenance instead of rejecting a
    // DXC-produced clip-space position just because it was regrouped.
    else if(op==80 && n>=4 && widths[w[1]]>=2) {
      const auto width=widths[w[1]];
      Value v;
      for(size_t j=3;j<n;++j) {
        const auto a=get(w[j]);
        if(a.empty() || a.size()>width-v.size()){v.clear();break;}
        v.insert(v.end(),a.begin(),a.end());
      }
      put(w[2],w[1],std::move(v));
    }
    // OpSelect can change depth without changing X, Y or W. Only
    // lanes proven identical in BOTH alternatives survive the merge.
    else if(op==169 && n==6) {
      auto a=get(w[4]);const auto b=get(w[5]);
      if(a.empty() || a.size()!=b.size())continue;
      for(size_t j=0;j<a.size();++j)a[j]=merge(a[j],b[j]);
      put(w[2],w[1],std::move(a));
    }
    else if(op==46 && n==3 && widths[w[1]])put(w[2],w[1],Value(widths[w[1]],Zero));
    else if((op==65 || op==66) && n==5 && w[3]==shared && shared && constants.contains(w[4]))shared_member[w[2]]=constants[w[4]];
    else if(op==61 && n>=4) {
      if(w[3]==input) {
        Value lanes{X,Y,Z,W};
        lanes.resize(input_width);
        if(input_width==4u && input_w_is_one)lanes[3]=One;
        put(w[2],w[1],std::move(lanes));
      }
      else if(shared_member.contains(w[3]) && shared_member[w[3]]==2 && widths[w[1]]==2)put(w[2],w[1],{Zero,Zero});
    } else if(op==12 && n==8 && glsl && w[3]==glsl && w[4]==50u) {
      // GLSL.std.450 Fma: DXC may fuse the neutral half-pixel or
      // coordinate scale/add expressions. Prove each lane independently;
      // never assume an unknown multiplier or addend is neutral.
      const auto a=get(w[5]),b=get(w[6]),c=get(w[7]);
      const auto width=widths[w[1]];
      if(!width || a.size()!=width || b.size()!=width || c.size()!=width)continue;
      Value result(width,Unknown);
      for(size_t j=0;j<width;++j) {
        if(c[j]==Zero && a[j]==One)result[j]=b[j];
        else if(c[j]==Zero && b[j]==One)result[j]=a[j];
        else if((a[j]==Zero && b[j]!=Unknown) ||
                (b[j]==Zero && a[j]!=Unknown))result[j]=c[j];
      }
      put(w[2],w[1],std::move(result));
    } else if(op==12 && n==7 && glsl && w[3]==glsl && (w[4]==37 || w[4]==40 || w[4]==79 || w[4]==80)) {
      const auto a=get(w[5]),b=get(w[6]);
      if(a.size()!=b.size() || a.empty())continue;
      Value result(a.size(),Unknown);
      for(size_t j=0;j<a.size();++j)result[j]=merge(a[j],b[j]);
      put(w[2],w[1],std::move(result));
    } else if(op==12 && n==8 && glsl && w[3]==glsl && (w[4]==43u || w[4]==81u) &&
              require_inside_depth) {
      // FClamp/NClamp with known ordered endpoints. Require finite
      // input provenance, so even FClamp's NaN rules cannot manufacture
      // a coverage proof from an uninitialized or unknown register.
      const auto a=get(w[5]),lo=get(w[6]),hi=get(w[7]);
      if(a.empty() || a.size()!=lo.size() || a.size()!=hi.size())continue;
      Value result(a.size(),Unknown);
      for(size_t j=0;j<a.size();++j)
        if(bounded(a[j]) && lo[j]==Zero && (hi[j]==One || hi[j]==W))
          result[j]=hi[j]==One?UnitInterval:DepthInterval;
      put(w[2],w[1],std::move(result));
    }
    else if(op==79 && n>=6) {
      auto a=get(w[3]);const auto b=get(w[4]);
      const auto width=widths[w[1]];
      if(a.empty() || b.empty() || n-5u!=width)continue;
      a.insert(a.end(),b.begin(),b.end());
      Value out;
      for(size_t j=5;j<n;++j)out.push_back(w[j]<a.size()?a[w[j]]:Unknown);
      put(w[2],w[1],std::move(out));
    }
    else if(op==81 && n==5){auto a=get(w[3]);if(w[4]<a.size())put(w[2],w[1],{a[w[4]]});}
    else if(op==82 && n==6){auto a=get(w[3]),b=get(w[4]);if(a.size()==1 && w[5]<b.size()){b[w[5]]=a[0];put(w[2],w[1],b);}}
    else if(op==83 && n==4)put(w[2],w[1],get(w[3]));
    else if((op==129 || op==131 || op==133 || op==136 || op==142) && n==5){auto a=get(w[3]),b=get(w[4]);const auto width=widths[w[1]];if(a.empty())a=Value(width,Unknown);if(b.empty())b=Value(op==142?1:width,Unknown);if(op==142 && b.size()==1)b=Value(width,b[0]);if(a.size()!=width || b.size()!=width)continue;Value result(width,Unknown);for(size_t j=0;j<width;++j){if(op==129){if(a[j]==Zero)result[j]=b[j];else if(b[j]==Zero)result[j]=a[j];}else if(op==131){if(b[j]==Zero)result[j]=a[j];}else if(op==136){if(b[j]==One)result[j]=a[j];}else{if((a[j]==Zero && b[j]!=Unknown) || (b[j]==Zero && a[j]!=Unknown))result[j]=Zero;else if(a[j]==One)result[j]=b[j];else if(b[j]==One)result[j]=a[j];}}put(w[2],w[1],result);}
    else if(op==245 && n>=5 && (n&1u)){auto a=get(w[3]);if(a.empty())continue;for(size_t j=5;j<n;j+=2){auto b=get(w[j]);if(b.size()!=a.size()){a.clear();break;}for(size_t k=0;k<a.size();++k)a[k]=merge(a[k],b[k]);}put(w[2],w[1],a);}
    else if(op==62 && n>=3 && w[1]==position) {
      const auto a=get(w[2]);
      if(++position_stores!=1 || a.size()!=4 || a[0]!=X || a[1]!=Y ||
         (a[3]!=W && !(input_w_is_one && a[3]==One)) ||
         (require_inside_depth && !bounded(a[2])))return false;
      // Exact input Z, zero or W satisfy the clip range for any positive
      // finite W, provided the caller checks the actual input Z range.
      if(require_inside_depth && depth_requires_w_at_least_one)
        *depth_requires_w_at_least_one=!(a[2]==Z || a[2]==Zero || a[2]==W);
    }
  }
  return position_stores==1;
}
}
