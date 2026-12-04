#pragma once
#include "eor_spirv_depth20e4.h"
#include "eor_spirv_id_operands.h"
#include <algorithm>
#include <map>
#include <optional>
#include <span>
#include <set>
#include <utility>
namespace hulk::eor::aot {
// Late-test path with guest-space depth in [0,2). Sample-rate depth
// supports standalone center/flat interpolants and read-only texture
// operations. The source derivative control-flow contract still applies. The caller must separately prove D24FS8 target ownership,
// clear/resolve encoding, viewport and absence of unhandled depth bias.
// Original shader reads of FragCoord are left unchanged. The stored/tested
// depth is remapped to [0,1) and quantized; never apply this to D24 UNORM.
inline std::optional<std::vector<uint32_t>> LowerFragmentDepth20e4(
    std::span<const uint32_t> words,bool nearest_even,bool require_explicit_depth=false,bool sample_depth=false) {
  using Words=std::vector<uint32_t>;
  if(words.size()<5 || words[0]!=0x07230203u || !words[3] || words[3]>0x3fffffu)return {};
  const auto opof=[](uint32_t word){return word&65535u;};
  uint32_t main=0,coord=0,depth=0,glsl=0;
  size_t entry=0,types_begin=0,functions_begin=0;
  bool upper_left=false,depth_replacing=false;
  std::map<uint32_t,std::pair<uint32_t,Words>> types;
  std::map<uint32_t,std::pair<uint32_t,uint32_t>> vars;
  std::vector<uint32_t> interface_ids;
  std::map<uint32_t,uint32_t> locations;
  std::set<uint32_t> flat,unsupported_inputs;
  std::map<uint32_t,uint32_t> center_inputs;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=opof(words[i]);
    if(!n || n>words.size()-i)return {};
    const auto w=words.subspan(i,n);
    // Vulkan quad invocations share a sample index and span adjacent
    // framebuffer pixels. Re-evaluating all original non-flat interpolants
    // at pixel centers preserves the operands of source derivatives and
    // implicit LOD. The added SampleId is used only after source shading.
    // Source shaders must already obey Vulkan derivative control flow.
    const bool readonly_texture=(op>=87u && op<=95u) || op==100u;
    // Restrict opaque resources to read-only sampled images and samplers.
    // No storage image, input attachment, or multisampled sampled image.
    if(sample_depth && op==25u && (n!=9u || w[3]>3u || w[6]!=0u || w[7]!=1u || w[8]!=0u))return {};
    if(sample_depth) {
      if((op==17u && (n!=2u || (w[1]!=1u && w[1]!=51u))) ||
         (op==59u && (n<4u || (w[3]!=0u && w[3]!=1u && w[3]!=2u && w[3]!=3u && w[3]!=6u && w[3]!=7u))) ||
         (op==71u && n>=3u && w[2]==3u) || (op>=87u && op<=108u && !readonly_texture) || (op>=224u && op<=242u) ||
         (op==12u && n>=5u && w[4]>=76u && w[4]<=78u))return {};
      if(op==71u && n>=3u) {
        if(w[2]==30u) {if(n!=4u || !locations.emplace(w[1],w[3]).second)return {};}
        else if(w[2]==14u) {if(n!=3u || !flat.insert(w[1]).second)return {};}
        else if(w[2]!=0u && w[2]!=13u)unsupported_inputs.insert(w[1]);
      }
      if(op==72u && n>=4u && (w[3]==11u || (w[3]>=13u && w[3]<=17u) || w[3]==30u || w[3]==31u))return {};
      if(op==11u) {
        if(n!=6u || w[2]!=0x4c534c47u || w[3]!=0x6474732eu || w[4]!=0x3035342eu || w[5]!=0u || glsl)return {};
        glsl=w[1];
      }
    }
    if(op==15u) {
      if(main || n<5u || w[1]!=4u || w[3]!=0x6e69616du || w[4]!=0u)return {};
      main=w[2];entry=i;interface_ids.assign(w.begin()+5,w.end());
    } else if(op==16u) {
      if(n!=3u || !main || w[1]!=main)return {};
      if(w[2]==7u && !upper_left)upper_left=true;
      else if(w[2]==12u && !depth_replacing)depth_replacing=true;
      else return {}; // early tests, conservative depth and other execution modes
    } else if(op==331u || op==73u || op==74u || op==75u)return {};
    else if(op==71u && n==4u && w[2]==11u) {
      if(w[3]==15u) {if(coord)return {};coord=w[1];}
      if(w[3]==22u) {if(depth)return {};depth=w[1];}
    } else if(op==72u && n>=5u && w[3]==11u && (w[4]==15u || w[4]==22u))return {};
    if(op>=19u && op<=39u) {
      if(!types_begin)types_begin=i;
      if(n>=2u && op!=39u)types.emplace(w[1],std::pair{op,Words(w.begin()+2,w.end())});
    }
    if(op==54u && !functions_begin)functions_begin=i;
    if(op==59u && n>=4u && !functions_begin)vars.emplace(w[2],std::pair{w[1],w[3]});
    i+=n;
  }
  if(!main || !upper_left || !entry || !types_begin || !functions_begin ||
      bool(depth)!=depth_replacing || (require_explicit_depth && !depth_replacing) || (sample_depth && (depth_replacing || coord)))return {};
  const auto in_interface=[&](uint32_t value){return std::find(interface_ids.begin(),interface_ids.end(),value)!=interface_ids.end();};
  const auto matches_type=[&](uint32_t id,uint32_t op,const Words& args){const auto it=types.find(id);return it!=types.end() && it->second==std::pair{op,args};};
  const auto scalar_float=[&](uint32_t id){return matches_type(id,22u,{32u});};
  const auto variable_pointee=[&](uint32_t value,uint32_t storage)->uint32_t {
    const auto v=vars.find(value);if(v==vars.end() || v->second.second!=storage || !in_interface(value))return 0;
    const auto ptr=types.find(v->second.first);
    if(ptr==types.end() || ptr->second.first!=32u || ptr->second.second.size()!=2u || ptr->second.second[0]!=storage)return 0;
    return ptr->second.second[1];
  };
  if(sample_depth) {
    // UniformConstant may only hold a directly bound sampler, sampled
    // image, or combined image/sampler. Descriptor arrays and other opaque
    // resources are intentionally not admitted without ABI evidence.
    for(const auto& [var,info]:vars)if(info.second==0u) {
      (void)var;
      const auto ptr=types.find(info.first);
      if(ptr==types.end() || ptr->second.first!=32u || ptr->second.second.size()!=2u || ptr->second.second[0]!=0u)return {};
      const auto t=types.find(ptr->second.second[1]);
      if(t==types.end() || (t->second.first!=25u && t->second.first!=26u && t->second.first!=27u))return {};
      if(t->second.first==27u) {
        if(t->second.second.size()!=1u)return {};
        const auto img=types.find(t->second.second[0]);
        if(img==types.end() || img->second.first!=25u)return {};
      }
    }
    std::set<uint32_t> occupied;
    for(const auto& [var,info]:vars)if(info.second==1u) {
      const auto loc=locations.find(var);
      if(loc==locations.end() || loc->second>=15u || !occupied.insert(loc->second).second || unsupported_inputs.contains(var))return {};
      const auto t=variable_pointee(var,1u);
      if(!t)return {};
      uint32_t scalar=t;
      if(const auto v=types.find(t);v!=types.end() && v->second.first==23u) {
        if(v->second.second.size()!=2u || v->second.second[1]<2u || v->second.second[1]>4u)return {};
        scalar=v->second.second[0];
      }
      if(flat.contains(var)) {
        if(!scalar_float(scalar) && !matches_type(scalar,21u,{32u,0u}) && !matches_type(scalar,21u,{32u,1u}))return {};
      } else {
        if(!scalar_float(scalar))return {};
        center_inputs.emplace(var,t);
      }
    }
  }
  uint32_t coord_type=0,fp=0;
  if(coord) {
    coord_type=variable_pointee(coord,1u);const auto t=types.find(coord_type);
    if(t==types.end() || t->second.first!=23u || t->second.second.size()!=2u || t->second.second[1]!=4u || !scalar_float(t->second.second[0]))return {};
    fp=t->second.second[0];
  }
  if(depth) {
    const auto d=variable_pointee(depth,3u);
    if(!scalar_float(d) || (fp && fp!=d))return {};
    fp=d;
  }
  uint32_t bound=words[3];
  const auto id=[&](){return bound++;};
  const auto emit=[](Words& out,uint32_t op,std::initializer_list<uint32_t> args){out.push_back((uint32_t(args.size()+1u)<<16u)|op);out.insert(out.end(),args.begin(),args.end());};
  Words decl,annotations,out(words.begin(),words.begin()+5);
  const auto type=[&](uint32_t op,std::initializer_list<uint32_t> args){
    const Words a(args);for(const auto& [key,t]:types)if(t==std::pair{op,a})return key;
    const auto r=id();decl.push_back((uint32_t(args.size()+2u)<<16u)|op);decl.push_back(r);decl.insert(decl.end(),args.begin(),args.end());types.emplace(r,std::pair{op,a});return r;
  };
  const auto res=[&](Words& dest,uint32_t op,uint32_t t,std::initializer_list<uint32_t> args){const auto r=id();dest.push_back((uint32_t(args.size()+3u)<<16u)|op);dest.push_back(t);dest.push_back(r);dest.insert(dest.end(),args.begin(),args.end());return r;};
  if(!fp)fp=type(22u,{32u});
  const auto u=type(21u,{32u,0u}),b=type(20u,{});
  const auto c=MakeDepth20e4SpirvConstants([&](uint32_t t,uint32_t literal){return res(decl,43u,t,{literal});},fp,u);
  const auto half=res(decl,43u,fp,{0x3f000000u});
  Words extra_interface;
  uint32_t sample=0,zw=0,zw_type=0,si=0,center_offset=0;
  const bool add_glsl=sample_depth && !glsl;
  if(sample_depth) {
    if(add_glsl)glsl=id();
    zw_type=type(23u,{fp,2u});
    if(!center_inputs.empty()) {
      const auto zero=res(decl,43u,fp,{0u});
      center_offset=res(decl,44u,zw_type,{zero,zero});
    }
    const auto zp=type(32u,{1u,zw_type});
    zw=res(decl,59u,zp,{1u});emit(annotations,71u,{zw,30u,15u});
    si=type(21u,{32u,1u});const auto sp=type(32u,{1u,si});
    sample=res(decl,59u,sp,{1u});emit(annotations,71u,{sample,11u,18u});emit(annotations,71u,{sample,14u});
    extra_interface={zw,sample};
  }
  if(!depth) {
    if(!coord && !sample_depth) {
      coord_type=type(23u,{fp,4u});const auto ptr=type(32u,{1u,coord_type});
      coord=res(decl,59u,ptr,{1u});emit(annotations,71u,{coord,11u,15u});extra_interface.push_back(coord);
    }
    const auto ptr=type(32u,{3u,fp});depth=res(decl,59u,ptr,{3u});
    emit(annotations,71u,{depth,11u,22u});extra_interface.push_back(depth);
  }
  const auto result=[&](uint32_t op,uint32_t t,std::initializer_list<uint32_t> args){return res(out,op,t,args);};
  const auto quantize=[&](uint32_t guest){return EmitDepth20e4Quantize(result,fp,u,b,c,result(133u,fp,{guest,half}),nearest_even);};
  bool in_function=false,in_main=false,found_main=false,added_caps=false;
  size_t stores=0;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=opof(words[i]);const auto w=words.subspan(i,n);
    if(sample_depth && !added_caps && op!=17u) {
      emit(out,17u,{35u});emit(out,17u,{52u});added_caps=true;
    }
    if(add_glsl && op==14u)emit(out,11u,{glsl,0x4c534c47u,0x6474732eu,0x3035342eu,0u});
    if(i==types_begin)out.insert(out.end(),annotations.begin(),annotations.end());
    if(i==functions_begin)out.insert(out.end(),decl.begin(),decl.end());
    if(i==entry) {
      out.push_back((uint32_t(n+extra_interface.size())<<16u)|op);
      out.insert(out.end(),w.begin()+1,w.end());out.insert(out.end(),extra_interface.begin(),extra_interface.end());
      if(!depth_replacing)emit(out,16u,{main,12u});
      i+=n;continue;
    }
    if(op==54u) {
      if(n!=5u || in_function)return {};
      in_function=true;in_main=w[2]==main;
      if(in_main){if(found_main)return {};found_main=true;}
    } else if(op==56u) {if(!in_function)return {};in_function=false;in_main=false;}
    if(in_function && sample_depth && !center_inputs.empty()) {
      if(op==62u && n>=3u && center_inputs.contains(w[1]))return {};
      if(op==61u && n>=4u && center_inputs.contains(w[3])) {
        if(n!=4u || w[1]!=center_inputs.at(w[3]))return {};
        // Keep the original result ID so all downstream SSA uses, including
        // control flow and phi operands, remain unchanged.
        emit(out,12u,{w[1],w[2],glsl,78u,w[3],center_offset});
        i+=n;continue;
      }
      // Only direct loads are supported. Refuse input pointer aliasing.
      for(const auto& [var,t]:center_inputs) {
        (void)t;
        if(SpirvInstructionMayReferenceId(w,var))return {};
      }
    }
    if(in_function && depth_replacing) {
      // Direct depth stores only. Reading the old output or creating any
      // pointer alias would change the original shader's observable state.
      if(op==62u && n>=3u && w[1]==depth) {
        const auto q=quantize(w[2]);out.push_back(w[0]);out.push_back(depth);out.push_back(q);
        out.insert(out.end(),w.begin()+3,w.end());++stores;i+=n;continue;
      }
      if(SpirvInstructionMayReferenceId(w,depth))return {};
    }
    if(in_main && !depth_replacing && op==253u && n==1u) {
      uint32_t z=0;
      if(sample_depth) {
        const auto sid=result(61u,si,{sample});
        const auto at=result(12u,zw_type,{glsl,77u,zw,sid});
        const auto numerator=result(81u,fp,{at,0u});const auto denominator=result(81u,fp,{at,1u});
        z=result(136u,fp,{numerator,denominator});
      } else {
        const auto value=result(61u,coord_type,{coord});z=result(81u,fp,{value,2u});
      }
      emit(out,62u,{depth,quantize(z)});++stores;
    }
    out.insert(out.end(),w.begin(),w.end());i+=n;
  }
  if(!found_main || in_function || !stores)return {};
  out[3]=bound;return out;
}
} // namespace hulk::eor::aot
