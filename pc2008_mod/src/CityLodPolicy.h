#pragma once
namespace hulkpc {
// This is the linear EICityBlock LODDistance margin, not a squared
// distance. Preserve invalid/sentinel values and the original 1.5/2.0
// hysteresis multipliers in the engine. Never overflow a float.
constexpr float ScaleCityLodDistance(float original,float scale) noexcept {
  constexpr float maxValue=3.4028234663852886e38f;
  if(!(scale>=1.0f && scale<=2.0f) || !(original>0.0f) ||
     !(original<=maxValue/scale))return original;
  return original*scale;
}
}
