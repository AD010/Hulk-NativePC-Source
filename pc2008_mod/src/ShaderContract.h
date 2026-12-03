#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <algorithm>
#include <utility>
#include <string>
#include <map>
namespace hulkpc::shadercache {
struct Contract {
  uint32_t version{};
  std::vector<uint32_t> ctab, declarations;
  size_t commentBegin{}, commentEnd{};
};
// Only bounded native SM2/SM3 vertex or pixel bytecode. Compare original CTAB and DCL
// exactly: a replacement must preserve the published register ABI.
inline bool Parse(const uint32_t* p,size_t n,Contract& result) {
  if(!p || n<3 || n>131072 || (p[0]!=0xffff0200u && p[0]!=0xffff0300u &&
                        p[0]!=0xfffe0200u && p[0]!=0xfffe0300u))return false;
  Contract c;c.version=p[0];
  for(size_t at=1;at<n;) {
    uint32_t token=p[at++],op=token&0xffffu;
    if(op==0xffffu) {
      if(token!=0x0000ffffu || at!=n || c.ctab.empty())return false;
      result=std::move(c);return true;
    }
    if(op==0xfffeu) {
      size_t len=(token>>16)&0x7fffu;
      if(!len || len>n-at)return false;
      if(p[at]==0x42415443u) {
        if(!c.ctab.empty() || len<8)return false;
        c.ctab.assign(p+at,p+at+len);
        c.commentBegin=at-1; c.commentEnd=at+len;
      }
      at+=len;continue;
    }
    const size_t len=(token>>24)&15u;
    if(token&0x80000000u || len>n-at)return false;
    if(op==31u) { // DCL: semantic/sampler type and destination token
      if(len!=2)return false;
      c.declarations.insert(c.declarations.end(),p+at-1,p+at+len);
    }
    at+=len;
  }
  return false;
}
inline bool Compatible(const uint32_t* original,size_t n,const uint32_t* replacement,size_t m) {
  Contract a,b;
  return Parse(original,n,a) && Parse(replacement,m,b) && a.version==b.version &&
         a.ctab==b.ctab && a.declarations==b.declarations;
}

// Conservative leaf-only CTAB reader shared by runtime HLSL compilation.
// A distinct compiler may reorder records and change the creator string.
// Match names, register assignments and types, not those incidental bytes.
struct Binding {
  uint16_t set{}, index{}, count{}, cls{}, type{}, rows{}, cols{}, elements{};
  bool operator==(const Binding& b) const {
    return set==b.set && index==b.index && count==b.count && cls==b.cls &&
           type==b.type && rows==b.rows && cols==b.cols && elements==b.elements;
  }
};
inline bool ReflectLeaf(const Contract& c,std::map<std::string,Binding>& out) {
  if(c.ctab.size()<8)return false;
  const auto p=reinterpret_cast<const uint8_t*>(c.ctab.data()+1);
  const size_t n=(c.ctab.size()-1)*4;
  auto in=[&](size_t at,size_t len){return at<=n && len<=n-at;};
  auto u16=[&](size_t at)->uint16_t{return uint16_t(p[at])|uint16_t(p[at+1])<<8;};
  auto u32=[&](size_t at)->uint32_t{return uint32_t(u16(at))|uint32_t(u16(at+2))<<16;};
  if(u32(0)!=28 || u32(8)!=c.version)return false;
  const uint32_t count=u32(12), table=u32(16);
  if(count>256 || (count && table<28) || !in(table,size_t(count)*20))return false;
  std::map<std::string,Binding> bindings;
  bool usedFloat[256]{},usedSampler[16]{};
  for(size_t i=0;i<count;++i) {
    const size_t at=table+i*20;
    const uint32_t name=u32(at), ty=u32(at+12), def=u32(at+16);
    // D3DXSHADER_CONSTANTINFO::Reserved is not part of the register ABI.
    // Original PC ShaderEffects contain nonzero values here. Preserve the
    // original CTAB verbatim, but do not reject a compiler's reserved flags.
    if(name<28 || !in(name,1) || ty<28 || !in(ty,16))return false;
    size_t end=name;
    while(end<n && p[end] && end-name<128)++end;
    if(end==name || end==n || p[end])return false;
    Binding b{u16(at+4),u16(at+6),u16(at+8),u16(ty),u16(ty+2),
              u16(ty+4),u16(ty+6),u16(ty+8)};
    if(b.count!=1 || b.elements!=1 || u16(ty+10) || u32(ty+12))return false;
    if(b.set==2 && b.type==3 && b.rows==1 &&
       ((b.cls==0 && b.cols==1) || (b.cls==1 && b.cols>=2 && b.cols<=4))) {
      const unsigned limit=c.version==0xffff0200u?32u:
                           (c.version==0xffff0300u?224u:256u);
      if(b.index>=limit || usedFloat[b.index] || (def && (def<28 || !in(def,16))))return false;
      usedFloat[b.index]=true;
    } else if(b.set==3 && b.cls==4 && b.type==12 && b.rows==1 && b.cols==1) {
      const unsigned limit=c.version==0xfffe0200u?0u:(c.version==0xfffe0300u?4u:16u);
      if(b.index>=limit || usedSampler[b.index] || def)return false;
      usedSampler[b.index]=true;
    } else return false;
    if(!bindings.emplace(std::string(reinterpret_cast<const char*>(p+name),end-name),b).second)return false;
  }
  out=std::move(bindings);return true;
}
inline bool NormalizeCompiled(const std::vector<uint32_t>& original,
                              const std::vector<uint32_t>& compiled,
                              std::vector<uint32_t>& output,const char** reason=nullptr) {
  if(reason)*reason=nullptr;
  const auto fail=[&](const char* why){if(reason)*reason=why;return false;};
  Contract a,b;
  if(!Parse(original.data(),original.size(),a))return fail("original token stream");
  if(!Parse(compiled.data(),compiled.size(),b))return fail("compiled token stream");
  if(a.version!=b.version)return fail("shader model mismatch");
  if(a.declarations!=b.declarations)return fail("DCL mismatch");
  std::map<std::string,Binding> ar,br;
  if(!ReflectLeaf(a,ar))return fail("original CTAB leaf reflection");
  if(!ReflectLeaf(b,br))return fail("compiled CTAB leaf reflection");
  if(ar!=br)return fail("constant register/type/name mismatch");
  std::vector<uint32_t> normalized;
  normalized.insert(normalized.end(),compiled.begin(),compiled.begin()+b.commentBegin);
  normalized.insert(normalized.end(),original.begin()+a.commentBegin,original.begin()+a.commentEnd);
  normalized.insert(normalized.end(),compiled.begin()+b.commentEnd,compiled.end());
  if(!Compatible(original.data(),original.size(),normalized.data(),normalized.size()))return fail("normalized bytecode ABI mismatch");
  output=std::move(normalized);return true;
}
}
