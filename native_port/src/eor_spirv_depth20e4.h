#pragma once
#include <cstdint>
#include <initializer_list>
#include <vector>
namespace hulk::eor::aot {
// Input is a host depth in [0,1], representing the guest [0,2] range.
// Emit the exact unsigned Xenos 20e4 quantization as binary32. Opcodes
// follow SPIRV-Headers unified1. The caller provides float32/uint32/bool
// scalar types and places the constants in the global declaration section.
// All shifts are in [3,24], including the unselected normal/subnormal path.
struct Depth20e4SpirvConstants {
  uint32_t zero,one,three,four,eight,twenty_three,ninety_one,one_twelve,one_fifteen,twenty_four;
  uint32_t fraction_mask,implicit_bit,round_mask,max_depth,positive_inf,subnormal_unit;
};
// result(op, type, operands) appends an instruction and returns its ID.
template<class Result>
uint32_t EmitDepth20e4Quantize(Result&& result,uint32_t f,uint32_t u,uint32_t b,
    const Depth20e4SpirvConstants& c,uint32_t depth,bool nearest_even) {
  const auto bits=result(124u,u,{depth});
  const auto valid=result(178u,b,{bits,c.positive_inf});
  const auto bounded=result(172u,b,{bits,c.max_depth});
  const auto clamped=result(169u,u,{bounded,c.max_depth,bits});
  const auto x=result(169u,u,{valid,clamped,c.zero});
  const auto exponent=result(194u,u,{x,c.twenty_three});
  const auto small=result(176u,b,{exponent,c.one_twelve});
  const auto too_small=result(176u,b,{exponent,c.ninety_one});
  const auto raw_shift=result(130u,u,{c.one_fifteen,exponent});
  const auto limited=result(169u,u,{too_small,c.twenty_four,raw_shift});
  const auto shift=result(169u,u,{small,limited,c.four});
  const auto fraction=result(199u,u,{x,c.fraction_mask});
  const auto sig=result(197u,u,{fraction,c.implicit_bit});
  auto q=result(194u,u,{sig,shift});
  auto normal=x;
  if(nearest_even) {
    const auto step=result(196u,u,{c.one,shift});
    const auto mask=result(130u,u,{step,c.one});
    const auto rem=result(199u,u,{sig,mask});
    const auto half=result(194u,u,{step,c.one});
    const auto greater=result(172u,b,{rem,half});
    const auto equal=result(170u,b,{rem,half});
    const auto odd=result(199u,u,{q,c.one});
    const auto odd_bool=result(170u,b,{odd,c.one});
    const auto tie=result(167u,b,{equal,odd_bool});
    const auto increment=result(166u,b,{greater,tie});
    q=result(128u,u,{q,result(169u,u,{increment,c.one,c.zero})});
    const auto low=result(194u,u,{x,c.three});
    const auto parity=result(199u,u,{low,c.one});
    normal=result(128u,u,{x,result(128u,u,{c.three,parity})});
  }
  q=result(169u,u,{too_small,c.zero,q});
  const auto sub=result(133u,f,{result(112u,f,{q}),c.subnormal_unit});
  const auto n=result(124u,f,{result(199u,u,{normal,c.round_mask})});
  return result(169u,f,{small,sub,n});
}
// Constant callback: constant(type, literal). A literal is an IEEE bit word
// for float32, not an integer converted to float.
template<class Constant>
Depth20e4SpirvConstants MakeDepth20e4SpirvConstants(Constant&& constant,uint32_t f,uint32_t u) {
  return {constant(u,0),constant(u,1),constant(u,3),constant(u,4),constant(u,8),
      constant(u,23),constant(u,91),constant(u,112),constant(u,115),constant(u,24),
      constant(u,0x7fffff),constant(u,0x800000),constant(u,0xfffffff8),
      constant(u,0x3f7ffff8),constant(u,0x7f800000),constant(f,0x2e000000)};
}
// Standalone compute fixture uses the identical quantizer as the fragment
// lowering. One uint32 storage-buffer element per invocation, in place.
inline std::vector<uint32_t> BuildDepth20e4ComputeSpirv(bool nearest_even) {
  using Words=std::vector<uint32_t>;
  Words head,annotations,decl,body;
  uint32_t bound=1;
  const auto id=[&](){return bound++;};
  const auto emit=[](Words& out,uint32_t op,std::initializer_list<uint32_t> args){
    out.push_back((uint32_t(args.size()+1u)<<16u)|op);out.insert(out.end(),args.begin(),args.end());
  };
  const auto type=[&](uint32_t op,std::initializer_list<uint32_t> args){
    const auto r=id();decl.push_back((uint32_t(args.size()+2u)<<16u)|op);decl.push_back(r);
    decl.insert(decl.end(),args.begin(),args.end());return r;
  };
  const auto res=[&](Words& out,uint32_t op,uint32_t t,std::initializer_list<uint32_t> args){
    const auto r=id();out.push_back((uint32_t(args.size()+3u)<<16u)|op);out.push_back(t);out.push_back(r);
    out.insert(out.end(),args.begin(),args.end());return r;
  };
  const auto main=id();
  const auto v=type(19,{}),b=type(20,{}),u=type(21,{32,0}),f=type(22,{32});
  const auto fn=type(33,{v}),uv3=type(23,{u,3});
  const auto arr=type(29,{u}),block=type(30,{arr});
  const auto pblock=type(32,{2,block}),pu=type(32,{2,u}),pinput=type(32,{1,uv3});
  const auto c=MakeDepth20e4SpirvConstants([&](uint32_t t,uint32_t x){return res(decl,43,t,{x});},f,u);
  const auto gid=res(decl,59,pinput,{1}),buf=res(decl,59,pblock,{2});
  emit(head,17,{1});emit(head,14,{0,1});emit(head,15,{5,main,0x6e69616d,0,gid});
  emit(head,16,{main,17,64,1,1});
  emit(annotations,71,{gid,11,28}); // GlobalInvocationId
  emit(annotations,71,{arr,6,4}); // ArrayStride
  emit(annotations,71,{block,3}); // BufferBlock, SPIR-V 1.0 storage buffer
  emit(annotations,72,{block,0,35,0}); // Offset
  emit(annotations,71,{buf,34,0});emit(annotations,71,{buf,33,0});
  emit(body,54,{v,main,0,fn});emit(body,248,{id()});
  const auto result=[&](uint32_t op,uint32_t t,std::initializer_list<uint32_t> args){return res(body,op,t,args);};
  const auto index=result(81,u,{result(61,uv3,{gid}),0});
  const auto ptr=result(65,pu,{buf,c.zero,index});
  const auto depth=result(124,f,{result(61,u,{ptr})});
  const auto quantized=EmitDepth20e4Quantize(result,f,u,b,c,depth,nearest_even);
  emit(body,62,{ptr,result(124,u,{quantized})});emit(body,253,{});emit(body,56,{});
  Words out{0x07230203,0x00010000,0,bound,0};
  for(const auto* part:{&head,&annotations,&decl,&body})out.insert(out.end(),part->begin(),part->end());
  return out;
}
} // namespace hulk::eor::aot
