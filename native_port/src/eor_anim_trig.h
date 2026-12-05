#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace hulk::eor::shared_anim {
// USA 82738910 / 827389E0. Constants from 82E32708, binary64
// polynomial with explicit fused operations. Default PPC rounding mode
// (nearest, ties to even). Preserve the separate argument reduction terms.
inline double OriginalTrigNearest(double x) noexcept {
  const double base=std::floor(x);
  const double fraction=x-base;
  return base+((fraction>.5 || (fraction==.5 && (static_cast<std::uint64_t>(base)&1u)))?1.:0.);
}
inline double OriginalTrigPolynomial(double reduced) noexcept {
  const double square=reduced*reduced;
  double p=std::fma(0x1.880ff6993df95p-49,square,-0x1.ae420dc08499cp-41);
  p=std::fma(p,square,0x1.6123c686ad430p-33);
  p=std::fma(p,square,-0x1.ae6454b5dc0abp-26);
  p=std::fma(p,square,0x1.71de3a524f063p-19);
  p=std::fma(p,square,-0x1.a01a01a013e1ap-13);
  p=std::fma(p,square,0x1.11111111110b0p-7);
  p=std::fma(p,square,-0x1.5555555555555p-3);
  return std::fma(p,square,1.)*reduced;
}
inline double OriginalTrigReduce(double x,double turns) noexcept {
  const double high=-std::fma(0x1.921fb54400000p+1,turns,-x);
  return -std::fma(0x1.0b4611a600000p-33,turns,-high);
}
inline double OriginalAnimationSin(double x) noexcept {
  if(x==0.)return x;
  const double magnitude=std::fabs(x);
  // Avoid the original out-of-domain integer conversion; returned value
  // is NaN, but the PPC floating-point status flags are not modeled.
  if(!(magnitude<220000000.))return std::numeric_limits<double>::quiet_NaN();
  const double turns=OriginalTrigNearest(magnitude*0x1.45f306dc9c883p-2);
  double v=OriginalTrigPolynomial(OriginalTrigReduce(magnitude,turns));
  if(static_cast<std::uint64_t>(turns)&1u)v=-v;
  return v*(x>=0.?1.:-1.);
}
inline double OriginalAnimationCos(double x) noexcept {
  const double magnitude=std::fabs(x);
  if(magnitude==0.)return 1.;
  const double shifted=magnitude+0x1.921fb54442d18p+0;
  if(!(shifted<220000000.))return std::numeric_limits<double>::quiet_NaN();
  const double turns=OriginalTrigNearest(shifted*0x1.45f306dc9c883p-2);
  double v=OriginalTrigPolynomial(OriginalTrigReduce(magnitude,turns-.5));
  if(static_cast<std::uint64_t>(turns)&1u)v=-v;
  return v;
}
// USA 82284A30: float input promoted to double, sine then cosine,
// each rounded to binary32 at the original frsp/store boundary.
inline std::array<float,2> OriginalAnimationSinCos(float angle) noexcept {
  return {static_cast<float>(OriginalAnimationSin(angle)),static_cast<float>(OriginalAnimationCos(angle))};
}
} // namespace hulk::eor::shared_anim
