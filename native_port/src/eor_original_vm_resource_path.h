#pragma once
#include "eor_original_vm_reference_ops.h"
#include <array>

namespace hulk::eor::source_fields {
// USA 826C7130 -> 826AF9B0/826AF1E8, 826AF790, 826AF340,
// 826C70C0 -> 826B0778. Local 260-byte string buffers have no heap
// ownership. Normalize without exposing private stack addresses.
// The last dot is removed BEFORE searching the last backslash/colon.
// Backslash takes precedence over colon, regardless of their order.
struct OriginalVmResourcePath {
  std::array<std::uint8_t,260> bytes{};
  std::uint32_t length=0;
};
template<class Ops> OriginalVmResourcePath NormalizeOriginalVmResourcePath(std::uint32_t text,Ops& ops){
  OriginalVmResourcePath out;
  if(!text)text=ops.ReadWord(0x82e30c60u);
  while(out.length<259u){const auto c=ops.ReadByte(text+out.length);if(!c)break;
    out.bytes[out.length++]=static_cast<std::uint8_t>(c==47u?92u:c);}
  for(auto i=out.length;i;--i)if(out.bytes[i-1u]==46u){out.length=i-1u;break;}
  std::uint32_t start=0;
  for(auto i=out.length;i;--i)if(out.bytes[i-1u]==92u){start=i;break;}
  if(!start)for(auto i=out.length;i;--i)if(out.bytes[i-1u]==58u){start=i;break;}
  out.length-=start;
  for(std::uint32_t i=0;i<out.length;++i)out.bytes[i]=out.bytes[start+i];
  out.bytes[out.length]=0u;return out;
}
// 826B46B0 hash of normalized basename. Reuse the recovered CRC table
// and implementation; private input view is bounded by the array.
inline std::uint32_t HashOriginalVmResourcePath(const OriginalVmResourcePath& path){
  struct View{const OriginalVmResourcePath& path;
    std::uint32_t ReadByte(std::uint32_t i){return path.bytes.at(i);}
  } view{path};
  return HashOriginalVmIdentifierSpan(0u,path.length,view);
}
// 826C7130 first publishes zero, then the hash unless initial normalized
// text is empty or exactly ".". Always notifies, even unchanged. The
// owner field +16 is never touched. Private copies are collapsed; valid
// stable NUL-terminated input and nonaliasing live object required.
template<class Ops> void SetOriginalVmReferencePath(std::uint32_t value,std::uint32_t text,Ops& ops){
  ops.WriteWord(value+12u,0u);
  const auto source=text?text:ops.ReadWord(0x82e30c60u);
  const auto first=ops.ReadByte(source);
  if(first&&(first!=46u||ops.ReadByte(source+1u))){
    const auto path=NormalizeOriginalVmResourcePath(source,ops);
    ops.WriteWord(value+12u,HashOriginalVmResourcePath(path));
  }
  NotifyOriginalVmValue(value,ops);
}
} // namespace hulk::eor::source_fields
