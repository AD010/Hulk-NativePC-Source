#pragma once
#include "eor_vm_integer_ops.h"
#include <array>
#include <cstddef>
#include <optional>

namespace hulk::eor::vm {
// Original USA EInstance leaf methods; independently matched PC bodies.
// The registered descriptor addresses are not host pointers. The live
// dispatcher descriptor has a DIFFERENT layout from the static table.
enum class ScalarOp : uint8_t { Add,Sub,Neg,Mul,Div,Mod,Lt,Gt,Le,Ge,Eq,Ne,ByteEq,ByteNe,FloatLt,FloatGt,FloatLe,FloatGe,FloatEq,FloatNe };
struct ScalarMethod {
  uint32_t entry,registration;
  uint8_t bytes,arity,input_width,output_width;
  uint64_t fingerprint;
  ScalarOp op;
};
inline constexpr std::array<ScalarMethod,20> kScalarMethods{{
  {0x82645e08,0x82e2dca0,44,2,4,4,0xc16216cff373947aull,ScalarOp::Add},
  {0x82645e38,0x82e2dcc8,44,2,4,4,0x7a7ea0affa307b4aull,ScalarOp::Sub},
  {0x82645e68,0x82e2dcdc,36,1,4,4,0x02d111a206907c6bull,ScalarOp::Neg},
  {0x82645e90,0x82e2dd04,44,2,4,4,0x0528e1c62efdf685ull,ScalarOp::Mul},
  {0x82645ec0,0x82e2dd2c,80,2,4,4,0x8d76a858f0462fd6ull,ScalarOp::Div},
  {0x82645f10,0x82e2dd54,88,2,4,4,0xde382a5dede004f5ull,ScalarOp::Mod},
  {0x82645f68,0x82e2dde0,56,2,4,1,0xbd3950188a4b58daull,ScalarOp::Lt},
  {0x82645fa0,0x82e2ddf4,56,2,4,1,0x0f7d56be25de9d78dull,ScalarOp::Gt},
  {0x82645fd8,0x82e2de08,56,2,4,1,0xbb2ea89d10d1cb20ull,ScalarOp::Le},
  {0x82646010,0x82e2de1c,56,2,4,1,0x191ffe36e8f24d73ull,ScalarOp::Ge},
  {0x82646048,0x82e2de30,52,2,4,1,0x039c6cf8aafcfdf8ull,ScalarOp::Eq},
  {0x82646080,0x82e2de44,56,2,4,1,0x0b1e63141a27d39bull,ScalarOp::Ne},
  {0x82646238,0x82e2dea8,52,2,1,1,0x80525fc46bed3a98ull,ScalarOp::ByteEq},
  {0x82646270,0x82e2debc,56,2,1,1,0x5aaf9df93f38933bull,ScalarOp::ByteNe},
  {0x826463a8,0x82e2dfe8,56,2,4,1,0x2bd8243b7ab2c30aull,ScalarOp::FloatLt},
  {0x826463e0,0x82e2dffc,56,2,4,1,0x6c1ac1e6eadc787dull,ScalarOp::FloatGt},
  {0x82646418,0x82e2e010,56,2,4,1,0xd998df00963dc750ull,ScalarOp::FloatLe},
  {0x82646450,0x82e2e024,56,2,4,1,0x7fe2ebbeef7be3a3ull,ScalarOp::FloatGe},
  {0x82646488,0x82e2e038,56,2,4,1,0xf4b5e794ae18a480ull,ScalarOp::FloatEq},
  {0x826464c0,0x82e2e04c,56,2,4,1,0x8dfb8775a010944dull,ScalarOp::FloatNe}
}};
// For finite normal binary32 values and either signed zero, PPC fcmpu
// and original x86 comparison predicates agree. Use integer ordering so
// host MXCSR rounding/FTZ/DAZ do not change the result. Exceptional and
// subnormal values stay in the original VM (FPSCR behavior is not ported).
inline constexpr bool OrdinaryFloatBits(uint32_t v) noexcept {
  const auto exponent=v&0x7f800000u;
  return exponent!=0x7f800000u && (exponent!=0u || (v&0x007fffffu)==0u);
}
inline constexpr uint32_t FloatOrderKey(uint32_t v) noexcept {
  if((v&0x7fffffffu)==0u)v=0u;
  return (v&0x80000000u)?~v:(v^0x80000000u);
}
inline std::optional<uint32_t> EvaluateScalar(ScalarOp op,uint32_t a,uint32_t b) noexcept {
  switch(op) {
    case ScalarOp::Add:return Add(a,b);
    case ScalarOp::Sub:return Sub(a,b);
    case ScalarOp::Neg:return Neg(a);
    case ScalarOp::Mul:return Mul(a,b);
    case ScalarOp::Div:case ScalarOp::Mod:{
      uint32_t q=0,r=0;
      if(DivMod(a,b,q,r)!=DivisionStatus::Ok)return {};
      return op==ScalarOp::Div?q:r;
    }
    case ScalarOp::Lt:return Less(a,b);
    case ScalarOp::Gt:return Greater(a,b);
    case ScalarOp::Le:return LessEqual(a,b);
    case ScalarOp::Ge:return GreaterEqual(a,b);
    case ScalarOp::Eq:case ScalarOp::ByteEq:return Equal(a,b);
    case ScalarOp::Ne:case ScalarOp::ByteNe:return NotEqual(a,b);
    case ScalarOp::FloatLt:case ScalarOp::FloatGt:case ScalarOp::FloatLe:
    case ScalarOp::FloatGe:case ScalarOp::FloatEq:case ScalarOp::FloatNe:{
      if(!OrdinaryFloatBits(a) || !OrdinaryFloatBits(b))return {};
      const auto x=FloatOrderKey(a),y=FloatOrderKey(b);
      switch(op) {
        case ScalarOp::FloatLt:return x<y;
        case ScalarOp::FloatGt:return x>y;
        case ScalarOp::FloatLe:return x<=y;
        case ScalarOp::FloatGe:return x>=y;
        case ScalarOp::FloatEq:return x==y;
        case ScalarOp::FloatNe:return x!=y;
        default:return {};
      }
    }
  }
  return {};
}
// Native write transaction prepared at the existing original dispatcher
// callback boundary. A byte result preserves the other three bytes of
// the aligned cell word. Exceptional division stays with the original VM.
struct ScalarWrite {uint32_t address,expected,replacement;};
template<class Read>
std::optional<ScalarWrite> PlanOriginalScalarFrame(uint32_t entry,uint32_t lr,
    uint32_t vm,uint32_t descriptor,uint32_t context,Read&& read) noexcept try {
  if(lr!=0x825ea158u || !vm || !descriptor || !context)return {};
  const ScalarMethod* spec=nullptr;
  for(const auto& m:kScalarMethods)if(m.entry==entry){spec=&m;break;}
  if(!spec)return {};
  auto read_value=[&](uint32_t base,uint32_t offset,uint32_t width)->std::optional<uint32_t> {
    if(!base || uint64_t(base)+offset+width>(uint64_t{1}<<32))return {};
    std::array<uint8_t,4> b{};
    if(!read(base+offset,b.data(),width))return {};
    uint32_t value=0;for(uint32_t i=0;i<width;++i)value=(value<<8)|b[i];
    return value;
  };
  auto word=[&](uint32_t base,uint32_t offset){return read_value(base,offset,4);};
  std::array<uint8_t,88> code{};
  if(!read(entry,code.data(),spec->bytes))return {};
  uint64_t hash=0xcbf29ce484222325ull;
  for(size_t i=0;i<spec->bytes;++i)hash=(hash^code[i])*0x100000001b3ull;
  if(hash!=spec->fingerprint || word(spec->registration,4)!=entry ||
      word(descriptor,0)!=entry ||
      read_value(descriptor,8,1)!=(spec->output_width==1?uint32_t('b'):uint32_t('i')))return {};
  // The dispatcher reaches this callback only through the authenticated
  // indirect call at 825ea154, with the VM context in r3.
  std::array<uint8_t,16> dispatch{};
  if(!read(0x825ea148u,dispatch.data(),dispatch.size()))return {};
  uint64_t dispatch_hash=0xcbf29ce484222325ull;
  for(const auto byte:dispatch)dispatch_hash=(dispatch_hash^byte)*0x100000001b3ull;
  if(dispatch_hash!=0x444bd0ad94633086ull)return {};
  const auto frame=word(vm,0);
  if(!frame || word(*frame,0)!=context)return {};
  const auto output=word(*frame,4),args=word(context,8);
  if(!output || !*output || (*output&3u) || *output>UINT32_MAX-15u || !args)return {};
  const auto left=word(*args,0);
  const auto a=left?read_value(*left,12,spec->input_width):std::nullopt;
  if(!a)return {};
  uint32_t b=0;
  if(spec->arity==2) {
    const auto right=word(*args,4);
    const auto value=right?read_value(*right,12,spec->input_width):std::nullopt;
    if(!value)return {};
    b=*value;
  }
  const auto result=EvaluateScalar(spec->op,*a,b),previous=word(*output,12);
  if(!result || !previous)return {};
  const uint32_t replacement=spec->output_width==1?((*previous&0x00ffffffu)|(*result<<24)):*result;
  return ScalarWrite{*output+12,*previous,replacement};
} catch (...) {return {};}
// The caller owns the scoped original dispatch and supplies an atomic BE32
// compare/exchange. A rejected frame or unsuccessful publication is never
// reported as handled, so the original method remains authoritative.
template<class Read,class CompareWord>
bool TryOriginalScalarFrame(uint32_t entry,uint32_t lr,uint32_t vm,
    uint32_t descriptor,uint32_t context,Read&& read,CompareWord&& compare_word) noexcept try {
  const auto plan=PlanOriginalScalarFrame(entry,lr,vm,descriptor,context,read);
  return plan && compare_word(plan->address,plan->expected,plan->replacement);
} catch (...) {return false;}
} // namespace hulk::eor::vm
