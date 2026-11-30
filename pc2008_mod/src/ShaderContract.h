#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <algorithm>
#include <utility>
namespace hulkpc::shadercache {
struct Contract {
  uint32_t version{};
  std::vector<uint32_t> ctab, declarations;
};
// Only bounded SM2/SM3 pixel bytecode. Compare original CTAB and DCL
// exactly: a replacement must preserve the published register ABI.
inline bool Parse(const uint32_t* p,size_t n,Contract& result) {
  if(!p || n<3 || n>131072 || (p[0]!=0xffff0200u && p[0]!=0xffff0300u))return false;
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
}
