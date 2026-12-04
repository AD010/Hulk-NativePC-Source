#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <utility>
#include <vector>
#include "eor_spirv_literal_string.h"
namespace hulk::eor::aot {
// Conservative coverage proof, not a shader translator. On every reachable
// terminating path of the actual main entry there must be a complete
// float4 store. Any possible discard, coverage output, unknown call,
// unreachable terminator or loop invalidates the proof. A FragDepth
// output can be ignored for COLOR coverage only when the caller proves
// depth/stencil cannot reject any fragment. It never proves depth contents.
inline bool ScalarGuaranteedFullOutput(std::span<const uint32_t> words,bool vertex,
                                      bool zero_shared_flags=false,
                                      bool depth_cannot_reject=false) {
  if(words.size()<5 || words[0]!=0x07230203u)return false;
  struct Var {uint32_t type=0,storage=0;};
  struct Type {uint32_t op=0,a=0,b=0;};
  struct Deco {uint32_t location=UINT32_MAX,builtin=UINT32_MAX,component=0,index=0,
      set=UINT32_MAX,binding=UINT32_MAX;};
  std::map<uint32_t,Var> vars;
  std::map<uint32_t,Type> types;
  std::map<uint32_t,Deco> deco;
  std::map<uint32_t,std::vector<uint32_t>> structs;
  std::map<std::pair<uint32_t,uint32_t>,uint32_t> offsets;
  std::map<uint32_t,uint32_t> constants;
  std::map<uint32_t,std::string> names;
  std::set<uint32_t> entry_ids,depth_replacing_entries;
  uint32_t main=0;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return false;
    const auto w=words.subspan(i,n);i+=n;
    if(op==15u && n>=5u && w[1]==(vertex?0u:4u) && w[3]==0x6e69616du && !w[4]) {
      if(main || !w[2])return false;
      main=w[2];entry_ids.insert(w.begin()+5,w.end());
    } else if(op==16u && n==3u && w[2]==12u) {
      depth_replacing_entries.insert(w[1]); // ExecutionMode DepthReplacing
    } else if(op==5u && n>=3u) {
      const auto name=DecodeTerminalSpirvString(w.subspan(2));if(!name)return false;
      names[w[1]]=*name;
    } else if(op==59u && n>=4u)vars[w[2]]={w[1],w[3]};
    else if((op==21u || op==23u || op==32u) && n==4u)types[w[1]]={op,w[2],w[3]};
    else if(op==22u && n==3u)types[w[1]]={op,w[2],0};
    else if(op==20u && n==2u)types[w[1]]={op,0,0};
    else if(op==30u && n>=2u)structs[w[1]].assign(w.begin()+2,w.end());
    else if(op==43u && n==4u && types.contains(w[1]) &&
            types.at(w[1]).op==21u && types.at(w[1]).a==32u)constants[w[2]]=w[3];
    else if((op==41u || op==42u) && n==3u)constants[w[2]]=op==41u?1u:0u;
    else if(op==71u && n==4u) {
      auto& d=deco[w[1]];
      switch(w[2]) {
        case 11u:d.builtin=w[3];break;
        case 30u:d.location=w[3];break;
        case 31u:d.component=w[3];break;
        case 32u:d.index=w[3];break;
        case 33u:d.binding=w[3];break;
        case 34u:d.set=w[3];break;
        default:break;
      }
    } else if(op==72u && n==5u && w[3]==35u)offsets[{w[1],w[2]}]=w[4];
    // Group and member-based interface decorations require separate
    // reflection; don't infer a plain direct output from them.
    else if(op==73u || op==74u || op==75u)return false;
  }
  if(!main)return false;
  uint32_t output=0,shared=0,fragment_depth=0;
  for(const auto& [id,v]:vars) {
    if(v.storage==3u && entry_ids.contains(id)) {
      const auto d=deco.find(id);if(d==deco.end())return false;
      if(d->second.builtin!=UINT32_MAX) {
        // BuiltIn FragDepth (22) changes depth, not color coverage, if
        // the authenticated fixed state has no rejecting depth/stencil
        // test. Do not generalize this to SampleMask, stencil exports,
        // or unknown builtins. Require the original float32 output ABI.
        if(!vertex && depth_cannot_reject && d->second.builtin==22u) {
          if(fragment_depth || d->second.component || d->second.index ||
             d->second.location!=UINT32_MAX || !depth_replacing_entries.contains(main))return false;
          const auto ptr=types.find(v.type);
          if(ptr==types.end() || ptr->second.op!=32u || ptr->second.a!=3u)return false;
          const auto fp=types.find(ptr->second.b);
          if(fp==types.end() || fp->second.op!=22u || fp->second.a!=32u)return false;
          fragment_depth=id;
          continue;
        }
        if(!vertex || (d->second.builtin!=0u && d->second.builtin!=1u))return false;
        if(d->second.builtin!=0u)continue;
      } else if(vertex || d->second.location!=0u)continue;
      if(output || d->second.component || d->second.index)return false;
      const auto ptr=types.find(v.type);
      if(ptr==types.end() || ptr->second.op!=32u || ptr->second.a!=3u)return false;
      const auto vec=types.find(ptr->second.b);
      if(vec==types.end() || vec->second.op!=23u || vec->second.b!=4u)return false;
      const auto fp=types.find(vec->second.a);
      if(fp==types.end() || fp->second.op!=22u || fp->second.a!=32u)return false;
      output=id;
    }
    if(zero_shared_flags && !vertex && v.storage==2u && names.contains(id) &&
       names.at(id)=="HulkSharedConstants" && deco.contains(id)) {
      const auto& d=deco.at(id);
      const auto ptr=types.find(v.type);
      if(d.set!=2u || d.binding!=0u || ptr==types.end() || ptr->second.op!=32u ||
         ptr->second.a!=2u || !structs.contains(ptr->second.b))continue;
      const auto& members=structs.at(ptr->second.b);
      const auto offset=offsets.find({ptr->second.b,4u});
      if(members.size()!=5u || offset==offsets.end() || offset->second!=20u ||
         !types.contains(members[4]) || types.at(members[4]).op!=21u ||
         types.at(members[4]).a!=32u || types.at(members[4]).b!=0u)continue;
      if(shared)return false;
      shared=id;
    }
  }
  if(!output)return false;
  struct Block {uint8_t writes=0;bool bad=false,returns=false,terminated=false;
      std::vector<uint32_t> next;};
  std::map<uint32_t,Block> blocks;
  std::set<uint32_t> flag_pointers;
  uint32_t entry=0,active=0;
  bool in_main=false,found_main=false;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;
    const auto w=words.subspan(i,n);i+=n;
    if(op==54u && n==5u) {
      in_main=w[2]==main;active=0;
      if(in_main){if(found_main)return false;found_main=true;}
    } else if(op==56u) {
      if(in_main && (!active || !blocks.at(active).terminated))return false;
      in_main=false;active=0;
    } else if(in_main && op==248u && n==2u) {
      if(active && !blocks.at(active).terminated)return false;
      active=w[1];if(!active || blocks.size()>=256u || !blocks.try_emplace(active).second)return false;
      if(!entry)entry=active;
    } else if(in_main && active) {
      auto& block=blocks.at(active);
      if(block.terminated)return false;
      if((op==65u || op==66u) && n==5u && shared && w[3]==shared &&
         constants.contains(w[4]) && constants.at(w[4])==4u)flag_pointers.insert(w[2]);
      else if(op==61u && n>=4u && flag_pointers.contains(w[3]))constants[w[2]]=0u;
      else if(op==83u && n==4u && constants.contains(w[3]))constants[w[2]]=constants.at(w[3]);
      else if(op==168u && n==4u && constants.contains(w[3]))constants[w[2]]=!constants.at(w[3]);
      else if(n==5u && constants.contains(w[3]) && constants.contains(w[4])) {
        const auto x=constants.at(w[3]),y=constants.at(w[4]);
        switch(op) {
          case 164u:case 170u:constants[w[2]]=x==y;break;
          case 165u:case 171u:constants[w[2]]=x!=y;break;
          case 166u:constants[w[2]]=bool(x)||bool(y);break;
          case 167u:constants[w[2]]=bool(x)&&bool(y);break;
          case 197u:constants[w[2]]=x|y;break;
          case 198u:constants[w[2]]=x^y;break;
          case 199u:constants[w[2]]=x&y;break;
          default:break;
        }
      }
      if(op==62u && n>=3u) {
        if(w[1]==output)block.writes|=1u;
        if(fragment_depth && w[1]==fragment_depth)block.writes|=2u;
      }
      if(op==57u || op==5380u)block.bad=true; // unknown call or demote
      if(op==249u && n==2u){block.next={w[1]};block.terminated=true;}
      else if(op==250u && (n==4u || n==6u)) {
        if(constants.contains(w[1]))block.next={constants.at(w[1])?w[2]:w[3]};
        else block.next={w[2],w[3]};
        block.terminated=true;
      } else if(op==253u && n==1u){block.returns=true;block.terminated=true;}
      else if(op==251u || op==252u || op==254u || op==255u || op==4416u) {
        block.bad=true;block.terminated=true;
      }
    }
  }
  if(!found_main || !entry || in_main)return false;
  // FragDepth is optional in the interface, but if declared with
  // DepthReplacing its value must be defined along every live return.
  // This still establishes only the color coverage contract.
  const uint8_t required=fragment_depth?3u:1u;
  std::map<std::pair<uint32_t,uint8_t>,uint8_t> marks;
  const std::function<bool(uint32_t,uint8_t)> visit=[&](uint32_t id,uint8_t written) {
    const auto it=blocks.find(id);
    if(it==blocks.end() || it->second.bad || !it->second.terminated)return false;
    written=static_cast<uint8_t>(written|it->second.writes);
    const auto key=std::pair{id,written};
    if(const auto m=marks.find(key);m!=marks.end())return m->second==2u;
    marks[key]=1u; // a reachable cycle is not a coverage proof
    if(it->second.returns) {if((written&required)!=required)return false;}
    else {
      if(it->second.next.empty())return false;
      for(const auto next:it->second.next)if(!visit(next,written))return false;
    }
    marks[key]=2u;return true;
  };
  return visit(entry,0u);
}
} // namespace hulk::eor::aot
