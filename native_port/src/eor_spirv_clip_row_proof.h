#pragma once
// Prove homogeneous X/Y clip output under independent positive scaling of
// two original float4 rows. Only the authenticated direct scalar UBO is
// considered. No shader name or effect hash proves the dataflow by itself.
// Unknown uses of scaled values or aliases fail closed, including control
// flow, non-position outputs, nonlinear operations and dynamic row indices.
#include "eor_spirv_id_operands.h"
#include "eor_spirv_literal_string.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace hulk::eor::aot {
struct ClipRowProof {
  const char* rejection=nullptr;
  uint32_t opcode=0;
  uint32_t extended_opcode=0;
  explicit operator bool() const noexcept {return !rejection;}
};
inline ClipRowProof ProveScalarClipRowScaling(std::span<const uint32_t> words,uint32_t first) {
  if(words.size()<5u || words[0]!=0x07230203u || first>252u)
    return {"invalid module or register range",0u};
  enum class L:uint8_t {Independent,Zero,X,Y,Undefined,Invalid};
  using V=std::vector<L>;
  const auto clean=[](L a){return a==L::Independent || a==L::Zero;};
  const auto cleanv=[&](const V& v){for(auto a:v)if(!clean(a))return false;return true;};
  const auto add=[](L a,L b){
    if(a==L::Invalid || b==L::Invalid || a==L::Undefined || b==L::Undefined)return L::Invalid;
    if(a==L::Zero)return b;
    if(b==L::Zero)return a;
    return a==b?a:L::Invalid;
  };
  const auto mul=[](L a,L b){
    if(a==L::Invalid || b==L::Invalid || a==L::Undefined || b==L::Undefined)return L::Invalid;
    if(a==L::Zero || b==L::Zero)return L::Zero;
    if(a==L::Independent)return b;
    if(b==L::Independent)return a;
    return L::Invalid;
  };
  std::map<uint32_t,uint32_t> widths,ints,storage,pointee,var_type;
  std::set<uint32_t> integer_types;
  std::map<uint32_t,V> values;
  uint32_t vertex=0,shared=0,position=0,glsl=0,fp=0;
  for(size_t i=5;i<words.size();) {
    const uint32_t n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return {"truncated instruction",op};
    const auto w=words.subspan(i,n);i+=n;
    if((op==5u || op==11u) && n>=3u) {
      const auto name=DecodeTerminalSpirvString(w.subspan(2));
      if(!name)return {"invalid literal string",op};
      if(op==5u && *name=="HulkVertexConstants"){if(vertex)return {"duplicate vertex block",op};vertex=w[1];}
      if(op==5u && *name=="HulkSharedConstants"){if(shared)return {"duplicate shared block",op};shared=w[1];}
      if(op==11u && *name=="GLSL.std.450"){if(glsl)return {"duplicate GLSL import",op};glsl=w[1];}
    } else if(op==21u && n==4u && w[2]==32u)integer_types.insert(w[1]);
    else if(op==22u && n==3u && w[2]==32u){if(fp)return {"duplicate float type",op};fp=w[1];widths[fp]=1u;}
    else if(op==23u && n==4u && w[2]==fp && fp && w[3]>=2u && w[3]<=4u)widths[w[1]]=w[3];
    else if(op==32u && n==4u)pointee[w[1]]=w[3];
    else if(op==43u && n==4u) {
      if(integer_types.contains(w[1]))ints[w[2]]=w[3];
      if(w[1]==fp && fp)values[w[2]]={w[3]==0u || w[3]==0x80000000u?L::Zero:L::Independent};
    } else if(op==59u && n>=4u){storage[w[2]]=w[3];var_type[w[2]]=w[1];}
    else if(op==71u && n==4u && w[2]==11u && w[3]==0u){if(position)return {"duplicate Position",op};position=w[1];}
  }
  const auto width=[&](uint32_t id)->uint32_t {const auto it=widths.find(id);return it==widths.end()?0u:it->second;};
  if(!vertex || !position || !storage.contains(vertex) || storage.at(vertex)!=2u ||
     !storage.contains(position) || storage.at(position)!=3u ||
     !pointee.contains(var_type.at(position)) || width(pointee.at(var_type.at(position)))!=4u ||
     (shared && (!storage.contains(shared) || storage.at(shared)!=2u)))
    return {"original float UBO or Position ABI unavailable",0u};
  enum class P:uint8_t {Root,Array,Register,Component,SharedRoot,HalfPixel,SharedOther};
  struct Ptr {P kind;uint32_t row=0;};
  std::map<uint32_t,Ptr> pointers{{vertex,{P::Root}}};
  if(shared)pointers.emplace(shared,Ptr{P::SharedRoot});
  const auto get=[&](uint32_t id)->V {const auto it=values.find(id);return it==values.end()?V{}:it->second;};
  const auto put=[&](uint32_t id,uint32_t type,V v){
    if(v.size()!=width(type) || v.empty())return false;
    for(const auto x:v)if(x==L::Invalid)return false;
    values[id]=std::move(v);return true;
  };
  const auto clean_uses=[&](std::span<const uint32_t> w){
    if(SpirvInstructionMayReferenceId(w,position))return false;
    for(const auto& p:pointers)if(SpirvInstructionMayReferenceId(w,p.first))return false;
    for(const auto& v:values)if(!cleanv(v.second) && SpirvInstructionMayReferenceId(w,v.first))return false;
    return true;
  };
  // A forward-only structured CFG is sufficient for this scalar shader.
  // Track all incoming predecessors before accepting a label. An edge to
  // an already processed label (including loops) is never admitted.
  bool in_function=false,ended=false,terminated=false,position_on_all_paths=false;
  unsigned functions=0,stores=0,returns=0;
  uint32_t current=0;
  std::set<uint32_t> labels,merge_targets;
  std::map<uint32_t,std::set<uint32_t>> predecessors;
  std::map<uint32_t,bool> completed_position;
  const auto edge=[&](uint32_t target){
    if(!current || !target || labels.contains(target))return false;
    predecessors[target].insert(current);return true;
  };
  for(size_t i=5;i<words.size();) {
    const uint32_t n=words[i]>>16u,op=words[i]&65535u;
    const auto w=words.subspan(i,n);i+=n;
    const auto fail=[&](const char* why){return ClipRowProof{why,op,op==12u && n>=5u?w[4]:0u};};
    if(op==54u){if(n!=5u || ++functions!=1u || ended)return fail("non-single entry function");in_function=true;continue;}
    if(op==56u){if(n!=1u || !in_function || !current || !terminated)return fail("invalid function end");in_function=false;ended=true;continue;}
    if(!in_function) {
      if(op==1u && n==3u && width(w[1]))values[w[2]]=V(width(w[1]),L::Undefined);
      else if(op==44u && n>=4u && width(w[1])) {
        V v;for(size_t j=3;j<n;++j){const auto a=get(w[j]);v.insert(v.end(),a.begin(),a.end());}
        if(!put(w[2],w[1],std::move(v)))return fail("unknown constant composite");
      } else if(op==46u && n==3u && width(w[1]))values[w[2]]=V(width(w[1]),L::Zero);
      continue;
    }
    if(op==8u || op==317u)continue;
    if(op==248u) {
      if(n!=2u || (current && !terminated) || !w[1] || labels.contains(w[1]))
        return fail("invalid control-flow label");
      current=w[1];terminated=false;position_on_all_paths=false;
      if(!labels.empty()) {
        const auto pred=predecessors.find(current);
        if(pred==predecessors.end() || pred->second.empty())return fail("unreachable or non-forward block");
        position_on_all_paths=true;
        for(const auto from:pred->second) {
          const auto prior=completed_position.find(from);
          if(prior==completed_position.end())return fail("unfinished predecessor");
          position_on_all_paths=position_on_all_paths && prior->second;
        }
      } else if(predecessors.contains(current))return fail("entry has predecessor");
      labels.insert(current);continue;
    }
    if(!current || terminated)return fail("instruction outside active block");
    if(op==247u) { // OpSelectionMerge: target label, SelectionControl
      if(n!=3u || !w[1] || labels.contains(w[1]))return fail("invalid selection merge");
      merge_targets.insert(w[1]);continue;
    }
    if(op==249u || op==250u) { // OpBranch / OpBranchConditional
      if(op==249u) {
        if(n!=2u || !edge(w[1]))return fail("backward or invalid branch");
      } else {
        if((n!=4u && n!=6u) || pointers.contains(w[1]) || w[1]==position ||
           !cleanv(get(w[1])) || !edge(w[2]) || !edge(w[3]))
          return fail("scaled condition or backward branch");
      }
      completed_position[current]=position_on_all_paths;terminated=true;continue;
    }
    if(op==253u) {
      if(n!=1u || !position_on_all_paths)return fail("return without definite Position");
      ++returns;completed_position[current]=true;terminated=true;continue;
    }
    if(op==245u) { // OpPhi: alternating value and predecessor label
      if(n<5u || !(n&1u))return fail("invalid phi shape");
      const auto pred=predecessors.find(current);
      if(pred==predecessors.end())return fail("phi without predecessors");
      std::set<uint32_t> incoming;
      V result;
      for(size_t j=3;j<n;j+=2u) {
        if(!pred->second.contains(w[j+1u]) || !incoming.insert(w[j+1u]).second)
          return fail("phi predecessor mismatch");
        if(pointers.contains(w[j]) || w[j]==position)return fail("tracked pointer phi");
        const auto v=get(w[j]);
        if(width(w[1])) {
          if(v.size()!=width(w[1]))return fail("unknown phi input");
          if(result.empty())result=v;
          else for(size_t lane=0;lane<v.size();++lane)result[lane]=add(result[lane],v[lane]);
        } else if(!cleanv(v))return fail("scaled non-float phi");
      }
      if(incoming!=pred->second)return fail("incomplete phi");
      if(width(w[1]) && !put(w[2],w[1],std::move(result)))return fail("non-homogeneous phi");
      continue;
    }
    if(op==55u || op==57u || (op>=245u && op<=255u))return fail("unsupported control flow");
    if((op==65u || op==66u) && n>=5u && pointers.contains(w[3])) {
      auto p=pointers.at(w[3]);size_t j=4u;
      const auto index=[&](uint32_t& out){if(j>=n || !ints.contains(w[j]))return false;out=ints.at(w[j++]);return true;};
      uint32_t k=0;
      if(p.kind==P::SharedRoot) {
        if(!index(k) || j!=n)return fail("unsupported shared block indexing");
        p.kind=k==2u?P::HalfPixel:P::SharedOther;
      } else {
        if(p.kind==P::Root){if(!index(k) || k!=0u)return fail("vertex block member mismatch");p.kind=P::Array;}
        if(p.kind==P::Array && j<n){if(!index(p.row) || p.row>=256u)return fail("dynamic or invalid vertex row");p.kind=P::Register;}
        if(p.kind==P::Register && j<n){if(!index(k) || k>=4u)return fail("invalid vertex lane");p.kind=P::Component;}
        if(j!=n || p.kind==P::HalfPixel || p.kind==P::SharedOther)return fail("unsupported pointer nesting");
      }
      if(!pointers.emplace(w[2],p).second)return fail("redefined pointer");
      continue;
    }
    if(op==61u && n>=4u && pointers.contains(w[3])) {
      const auto p=pointers.at(w[3]);const auto len=width(w[1]);
      if(n!=4u)return fail("unsupported tracked load operands");
      if(p.kind==P::HalfPixel){
        // Same zero shared half-pixel ABI used by ScalarPreservesClipXYW.
        if(len!=2u)return fail("half-pixel width mismatch");
        values[w[2]]=V(2,L::Zero);continue;
      }
      if(p.kind==P::SharedOther){if(len)values[w[2]]=V(len,L::Independent);continue;}
      if((p.kind!=P::Register || len!=4u) && (p.kind!=P::Component || len!=1u))return fail("unsupported vertex load shape");
      values[w[2]]=V(len,p.row==first?L::X:p.row==first+1u?L::Y:L::Independent);continue;
    }
    if(op==62u && n>=3u) {
      if(pointers.contains(w[1]) || pointers.contains(w[2]) || w[2]==position)return fail("tracked pointer store");
      const auto v=get(w[2]);
      if(w[1]==position) {
        if(n!=3u || ++stores!=1u || v.size()!=4u || v[0]!=L::X || v[1]!=L::Y || !clean(v[2]) || !clean(v[3]))
          return fail("Position lanes not independently scalable");
        position_on_all_paths=true;
      } else if(!cleanv(v))return fail("scaled value escapes Position");
      continue;
    }
    if(op==1u && n==3u && width(w[1])) {
      values[w[2]]=V(width(w[1]),L::Undefined);continue;
    }
    if(op==80u && n>=4u && width(w[1])) {
      V v;for(size_t j=3;j<n;++j){const auto a=get(w[j]);v.insert(v.end(),a.begin(),a.end());}
      if(!put(w[2],w[1],std::move(v)))return fail("unsupported composite construction");
      continue;
    }
    if(op==81u && n==5u && width(w[1])) {
      const auto a=get(w[3]);if(w[4]>=a.size() || !put(w[2],w[1],{a[w[4]]}))return fail("unsupported composite extraction");
      continue;
    }
    if(op==82u && n==6u && width(w[1])) {
      const auto a=get(w[3]);auto b=get(w[4]);
      if(a.size()!=1u || w[5]>=b.size())return fail("unsupported composite insertion");
      b[w[5]]=a[0];if(!put(w[2],w[1],std::move(b)))return fail("invalid inserted lane");
      continue;
    }
    if(op==79u && n>=6u && width(w[1])) {
      auto a=get(w[3]);const auto b=get(w[4]);if(a.empty() || b.empty())return fail("unknown shuffle input");
      a.insert(a.end(),b.begin(),b.end());V v;
      for(size_t j=5;j<n;++j){if(w[j]==0xffffffffu){v.push_back(L::Undefined);continue;}if(w[j]>=a.size())return fail("unknown shuffle lane");v.push_back(a[w[j]]);}
      if(!put(w[2],w[1],std::move(v)))return fail("invalid shuffle output");
      continue;
    }
    if((op==83u || op==127u) && n==4u && width(w[1])) {
      if(!put(w[2],w[1],get(w[3])))return fail("unknown copied or negated value");
      continue;
    }
    if((op==129u || op==131u || op==133u || op==136u || op==142u || op==148u) && n==5u && width(w[1])) {
      auto a=get(w[3]),b=get(w[4]);if(a.empty() || b.empty())return fail("unknown arithmetic input");
      if(op==142u && b.size()==1u)b.resize(a.size(),b.front());
      if(a.size()!=b.size())return fail("arithmetic width mismatch");
      for(size_t j=0;j<a.size();++j)a[j]=(op==129u || op==131u)?add(a[j],b[j]):
          op==136u?(b[j]==L::Independent && a[j]!=L::Undefined?a[j]:L::Invalid):mul(a[j],b[j]);
      if(op==148u){L v=L::Zero;for(auto x:a)v=add(v,x);a={v};}
      if(!put(w[2],w[1],std::move(a)))return fail("non-homogeneous arithmetic");
      continue;
    }
    // GLSL.std.450 component-wise homogeneous operations. Positive row
    // scaling commutes with abs, min/max and clamp when every nonzero
    // operand in the lane has the SAME scale. Never approve saturation
    // against an independent nonzero constant or a differently scaled row.
    if(op==12u && n>=6u && w[3]==glsl && glsl && width(w[1])) {
      const auto ext=w[4];const auto len=width(w[1]);
      if((ext==4u && n==6u) ||
         ((ext==37u || ext==40u || ext==79u || ext==80u) && n==7u) ||
         ((ext==43u || ext==81u) && n==8u)) {
        auto v=get(w[5]);
        if(v.size()!=len)return fail("unknown GLSL operand width");
        for(size_t k=6u;k<n;++k) {
          const auto operand=get(w[k]);
          if(operand.size()!=len)return fail("GLSL operand width mismatch");
          for(size_t j=0;j<len;++j)v[j]=add(v[j],operand[j]);
        }
        if(!put(w[2],w[1],std::move(v)))return fail("non-homogeneous GLSL operands");
        continue;
      }
    }
    if(op==12u && n==8u && w[3]==glsl && glsl && w[4]==50u && width(w[1])) {
      auto a=get(w[5]);const auto b=get(w[6]),c=get(w[7]);
      if(a.size()!=b.size() || a.size()!=c.size())return fail("Fma width mismatch");
      for(size_t j=0;j<a.size();++j)a[j]=add(mul(a[j],b[j]),c[j]);
      if(!put(w[2],w[1],std::move(a)))return fail("non-homogeneous Fma");
      continue;
    }
    if(op==169u && n==6u && width(w[1])) {
      if(!cleanv(get(w[3])))return fail("scaled select condition");
      auto a=get(w[4]);const auto b=get(w[5]);
      if(a.size()!=b.size())return fail("select width mismatch");
      for(size_t j=0;j<a.size();++j)a[j]=add(a[j],b[j]);
      if(!put(w[2],w[1],std::move(a)))return fail("non-homogeneous select");
      continue;
    }
    // Other instructions can consume only independent values. In a valid
    // SSA module all uses of a scaled row or tracked pointer are explicit.
    // Never silently classify an unknown scaled operation as independent.
    if(!clean_uses(w))return fail("unhandled scaled value or pointer use");
    const bool typed=op==1u || op==12u || op==61u || (op>=77u && op<=83u) ||
        (op>=109u && op<=124u) || (op>=126u && op<=148u) || op==169u;
    if(typed && n>=3u && width(w[1]))values[w[2]]=V(width(w[1]),L::Independent);
  }
  if(!ended || in_function || functions!=1u || labels.empty() || stores!=1u || !returns)
    return {"incomplete Position proof",0u};
  for(const auto& p:predecessors)if(!labels.contains(p.first))return {"unresolved branch target",0u};
  for(const auto label:merge_targets)if(!labels.contains(label))return {"unresolved selection merge",0u};
  return {};
}
} // namespace hulk::eor::aot
