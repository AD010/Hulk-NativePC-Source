#include "../src/eor_spirv_cube_gamma.h"
#include <array>
#include <cassert>
#include <cmath>
#include <limits>

int main() {
  using hulk::eor::aot::OriginalXenosGammaToLinearReference;
  const auto close=[](float a,float b,float tolerance=1.0e-7f) {
    return std::fabs(a-b)<=tolerance;
  };

  // Select the correct segment at each threshold; quantization may leave a
  // small step at the upper boundary, but it must remain bounded.
  assert(close(OriginalXenosGammaToLinearReference(0.0f),0.0f));
  assert(close(OriginalXenosGammaToLinearReference(1.0f),1.0f));
  assert(close(OriginalXenosGammaToLinearReference(64.0f/255.0f),64.0f/1023.0f));
  assert(close(OriginalXenosGammaToLinearReference(96.0f/255.0f),128.0f/1023.0f));
  assert(close(OriginalXenosGammaToLinearReference(192.0f/255.0f),516.0f/1023.0f));
  for(const float edge:std::array<float,3>{64.0f/255.0f,96.0f/255.0f,192.0f/255.0f}) {
    const float below=std::nextafter(edge,0.0f);
    const float at=OriginalXenosGammaToLinearReference(edge);
    const float before=OriginalXenosGammaToLinearReference(below);
    assert(before<=at);
    assert(at-before<0.0031f);
  }

  // Exhaustively check every source byte: output must remain bounded and
  // monotonic, with no discontinuity or >1 overshoot near the upper segment.
  float previous=-1.0f;
  for(unsigned code=0;code<=255;++code) {
    const float gamma=static_cast<float>(code)/255.0f;
    const float linear=OriginalXenosGammaToLinearReference(gamma);
    assert(std::isfinite(linear));
    assert(linear>=0.0f && linear<=1.0f);
    assert(linear>=previous);
    previous=linear;
  }
  assert(close(OriginalXenosGammaToLinearReference(-1.0f),0.0f));
  assert(close(OriginalXenosGammaToLinearReference(2.0f),1.0f));
  assert(close(OriginalXenosGammaToLinearReference(
      std::numeric_limits<float>::quiet_NaN()),0.0f));

  // The segment coefficients themselves are part of the regression ABI.
  using hulk::eor::aot::OriginalXenosGammaSegmentFor;
  const auto s0=OriginalXenosGammaSegmentFor(63.0f/255.0f);
  const auto s1=OriginalXenosGammaSegmentFor(64.0f/255.0f);
  const auto s2=OriginalXenosGammaSegmentFor(96.0f/255.0f);
  const auto s3=OriginalXenosGammaSegmentFor(192.0f/255.0f);
  assert(s0.multiplier==1.0f && s0.offset==0.0f);
  assert(s1.multiplier==2.0f && s1.offset==-64.0f);
  assert(s2.multiplier==4.0f && s2.offset==-256.0f);
  assert(s3.multiplier==8.0f && s3.offset==-1024.0f);
  return 0;
}
