#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
// Host semantic depth/stencil state. Values use the original comparison
// and stencil operation ordering; no register address, pitch or EDRAM
// placement is part of this representation.
enum class DepthCompare : uint8_t { Never,Less,Equal,LessEqual,Greater,NotEqual,GreaterEqual,Always };
enum class StencilAction : uint8_t { Keep,Zero,Replace,IncrementClamp,DecrementClamp,Invert,IncrementWrap,DecrementWrap };
struct NativeStencilFace {
  DepthCompare compare=DepthCompare::Never;
  StencilAction fail=StencilAction::Keep,depth_fail=StencilAction::Keep,pass=StencilAction::Keep;
  bool operator==(const NativeStencilFace&) const=default;
};
struct NativeDepthControl {
  bool depth_test=false,depth_write=false,stencil_test=false,two_sided=false;
  DepthCompare compare=DepthCompare::Never;
  NativeStencilFace front{},back{};
  bool operator==(const NativeDepthControl&) const=default;
};
inline constexpr NativeStencilFace DecodeLegacyStencilFace(uint32_t value) noexcept {
  return {DepthCompare(value&7u),StencilAction((value>>3u)&7u),
          StencilAction((value>>9u)&7u),StencilAction((value>>6u)&7u)};
}
inline constexpr NativeDepthControl DecodeLegacyDepthControl(uint32_t value) noexcept {
  return {bool(value&2u),bool(value&4u),bool(value&1u),bool(value&0x80u),
          DepthCompare((value>>4u)&7u),DecodeLegacyStencilFace(value>>8u),
          DecodeLegacyStencilFace(value>>20u)};
}
enum class DepthField : uint8_t { DepthTest,DepthWrite,Compare,StencilTest,TwoSided,
    FrontCompare,FrontFail,FrontDepthFail,FrontPass,BackCompare,BackFail,BackDepthFail,BackPass };
inline constexpr uint32_t DepthFieldCount=13u;
inline constexpr uint32_t DepthFieldValue(const NativeDepthControl& s,DepthField f) noexcept {
  switch(f) {
    case DepthField::DepthTest:return s.depth_test;
    case DepthField::DepthWrite:return s.depth_write;
    case DepthField::Compare:return uint32_t(s.compare);
    case DepthField::StencilTest:return s.stencil_test;
    case DepthField::TwoSided:return s.two_sided;
    case DepthField::FrontCompare:return uint32_t(s.front.compare);
    case DepthField::FrontFail:return uint32_t(s.front.fail);
    case DepthField::FrontDepthFail:return uint32_t(s.front.depth_fail);
    case DepthField::FrontPass:return uint32_t(s.front.pass);
    case DepthField::BackCompare:return uint32_t(s.back.compare);
    case DepthField::BackFail:return uint32_t(s.back.fail);
    case DepthField::BackDepthFail:return uint32_t(s.back.depth_fail);
    case DepthField::BackPass:return uint32_t(s.back.pass);
  }
  return 0;
}
inline constexpr void SetDepthField(NativeDepthControl& s,DepthField f,uint32_t v) noexcept {
  switch(f) {
    case DepthField::DepthTest:s.depth_test=bool(v&1u);break;
    case DepthField::DepthWrite:s.depth_write=bool(v&1u);break;
    case DepthField::Compare:s.compare=DepthCompare(v&7u);break;
    case DepthField::StencilTest:s.stencil_test=bool(v&1u);break;
    case DepthField::TwoSided:s.two_sided=bool(v&1u);break;
    case DepthField::FrontCompare:s.front.compare=DepthCompare(v&7u);break;
    case DepthField::FrontFail:s.front.fail=StencilAction(v&7u);break;
    case DepthField::FrontDepthFail:s.front.depth_fail=StencilAction(v&7u);break;
    case DepthField::FrontPass:s.front.pass=StencilAction(v&7u);break;
    case DepthField::BackCompare:s.back.compare=DepthCompare(v&7u);break;
    case DepthField::BackFail:s.back.fail=StencilAction(v&7u);break;
    case DepthField::BackDepthFail:s.back.depth_fail=StencilAction(v&7u);break;
    case DepthField::BackPass:s.back.pass=StencilAction(v&7u);break;
  }
}
struct NativeDepthWrites {
  NativeDepthControl state{};
  uint16_t fields=0;
  // Exact original USA setters. The two enable setters are additionally
  // conditioned on the logical presence of a depth/stencil attachment.
  // Unknown functions never manufacture evidence for another field.
  constexpr bool Apply(uint32_t method,uint32_t argument,bool depth_bound) noexcept {
    DepthField field;
    switch(method) {
      case 0x8287C758u:field=DepthField::DepthTest;if(!depth_bound)argument=0;break;
      case 0x8287C798u:field=DepthField::DepthWrite;break;
      case 0x8287C7C8u:field=DepthField::Compare;break;
      case 0x8287C800u:field=DepthField::StencilTest;if(!depth_bound)argument=0;break;
      case 0x8287C840u:field=DepthField::TwoSided;break;
      case 0x8287C878u:field=DepthField::FrontCompare;break;
      case 0x8287C8A8u:field=DepthField::FrontFail;break;
      case 0x8287C8E0u:field=DepthField::FrontDepthFail;break;
      case 0x8287C918u:field=DepthField::FrontPass;break;
      case 0x8287C948u:field=DepthField::BackCompare;break;
      case 0x8287C978u:field=DepthField::BackFail;break;
      case 0x8287C9B0u:field=DepthField::BackDepthFail;break;
      case 0x8287C9E8u:field=DepthField::BackPass;break;
      default:return false;
    }
    SetDepthField(state,field,argument);
    fields|=uint16_t(1u<<uint32_t(field));
    return true;
  }
  constexpr bool Matches(const NativeDepthControl& observed) const noexcept {
    if(fields&~((1u<<DepthFieldCount)-1u))return false;
    for(uint32_t i=0;i<DepthFieldCount;++i)if(fields&(1u<<i)) {
      const auto f=DepthField(i);
      if(DepthFieldValue(state,f)!=DepthFieldValue(observed,f))return false;
    }
    return true;
  }
  constexpr NativeDepthControl Overlay(NativeDepthControl inherited) const noexcept {
    for(uint32_t i=0;i<DepthFieldCount;++i)if(fields&(1u<<i)) {
      const auto f=DepthField(i);SetDepthField(inherited,f,DepthFieldValue(state,f));
    }
    return inherited;
  }
};
// Do not replace inherited or subsequently changed state with stale pass
// records. During migration the actual Draw is still the corroboration.
inline constexpr NativeDepthControl ResolveNativeDepthControl(uint32_t legacy,
    const std::optional<NativeDepthWrites>& source) noexcept {
  const auto observed=DecodeLegacyDepthControl(legacy);
  return source && source->Matches(observed)?source->Overlay(observed):observed;
}
// The original material setter obtains its renderer from the global
// 82E78710 -> object+0x378 -> renderer+0. Authenticate that device and
// its bound DSV before interpreting the material's dispatch table.
template<class Read> inline std::optional<uint32_t> ReadNativeDepthSourceWord(
    uint64_t at,Read read) noexcept {
  if(!at || at+4u>0x100000000ull)return {};
  std::array<std::byte,4> b{};
  if(!read(uint32_t(at),b.data(),b.size()))return {};
  return (std::to_integer<uint32_t>(b[0])<<24u)|(std::to_integer<uint32_t>(b[1])<<16u)|
      (std::to_integer<uint32_t>(b[2])<<8u)|std::to_integer<uint32_t>(b[3]);
}
template<class Read> inline std::optional<uint32_t> ReadOriginalEorRenderDevice(Read read) noexcept {
  const auto root=ReadNativeDepthSourceWord(0x82e78710u,read);
  if(!root || !*root || (*root&3u))return {};
  const auto renderer=ReadNativeDepthSourceWord(uint64_t(*root)+0x378u,read);
  if(!renderer || !*renderer || (*renderer&3u))return {};
  const auto device=ReadNativeDepthSourceWord(*renderer,read);
  if(!device || !*device || (*device&3u))return {};
  return device;
}
// 825F84C0 render-state loop (825F8520..825F8568): count=pass+88,
// first=BE16(pass+82), table=context+208, four bytes per ordered write.
// First BE16 is a byte displacement into the actual device dispatch
// table (+64), second BE16 is the setter argument. Resolve the live
// function pointer, never assume the displacement is a setter enum.
template<class Read> inline std::optional<NativeDepthWrites> ReadEngineDepthWrites(
    uint32_t context,const std::array<std::byte,92>& record,uint32_t device,
    bool depth_bound,Read read) noexcept {
  if(!context || !device || (context&3u) || (device&3u))return {};
  const auto count=std::to_integer<uint32_t>(record[88]);
  NativeDepthWrites result{};
  if(!count)return result;
  const auto first=(std::to_integer<uint32_t>(record[82])<<8u)|std::to_integer<uint32_t>(record[83]);
  const auto table=ReadNativeDepthSourceWord(uint64_t(context)+208u,read);
  if(!table || !*table || (*table&3u))return {};
  const uint64_t begin=uint64_t(*table)+uint64_t(first)*4u;
  if(begin+uint64_t(count)*4u>0x100000000ull)return {};
  std::array<std::byte,255u*4u> bytes{};
  const bool bulk=read(uint32_t(begin),bytes.data(),count*4u);
  for(uint32_t i=0;i<count;++i) {
    auto* b=bytes.data()+4u*i;
    if(!bulk && !read(uint32_t(begin+4u*i),b,4u))return {};
    const auto offset=(std::to_integer<uint32_t>(b[0])<<8u)|std::to_integer<uint32_t>(b[1]);
    const auto argument=(std::to_integer<uint32_t>(b[2])<<8u)|std::to_integer<uint32_t>(b[3]);
    if(offset&3u)return {};
    const auto target=ReadNativeDepthSourceWord(uint64_t(device)+64u+offset,read);
    if(!target || !*target || (*target&3u))return {};
    result.Apply(*target,argument,depth_bound);
  }
  return result;
}
} // namespace hulk::eor::native
