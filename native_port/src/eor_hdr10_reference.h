#pragma once
// CPU reference for an explicitly identified SDR Rec.709/sRGB frame going
// to a negotiated BT.2020/PQ HDR10 output. This does not enable HDR or infer
// the transfer function of an arbitrary UNORM render target.
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
namespace hulk::eor::gpu::hdr {
using Rgb=std::array<double,3>;
inline double SrgbToLinear(double v) noexcept {
  v=std::clamp(v,0.0,1.0);
  return v<=0.04045?v/12.92:std::pow((v+0.055)/1.055,2.4);
}
inline double NitsToPq(double nits) noexcept {
  constexpr double m1=2610.0/16384.0,m2=2523.0/32.0;
  constexpr double c1=3424.0/4096.0,c2=2413.0/128.0,c3=2392.0/128.0;
  const double l=std::pow(std::clamp(nits/10000.0,0.0,1.0),m1);
  return std::pow((c1+c2*l)/(1.0+c3*l),m2);
}
inline std::optional<Rgb> EncodeSdrWhiteToHdr10(Rgb encoded,double white_nits) noexcept {
  if(!std::isfinite(white_nits) || white_nits<=0.0 || white_nits>10000.0)
    return std::nullopt;
  for(auto& c:encoded) {
    if(!std::isfinite(c) || c<0.0 || c>1.0)return std::nullopt;
    c=SrgbToLinear(c);
  }
  // Rec.709 and BT.2020 share D65. Keep SDR reference white at the
  // selected paper-white luminance, without inverse tone mapping.
  constexpr double matrix[3][3]={{0.6274039,0.3292830,0.0433131},
      {0.0690973,0.9195404,0.0113623},{0.0163914,0.0880133,0.8955953}};
  Rgb pq{};
  for(size_t i=0;i<pq.size();++i) {
    double linear=0.0;
    for(size_t j=0;j<encoded.size();++j)linear+=matrix[i][j]*encoded[j];
    pq[i]=NitsToPq(linear*white_nits);
  }
  return pq;
}
}
