#pragma once
#include <cstdint>
namespace hulkpc {
struct PresentSample { bool report=false; double fps=0.0; };
// Per-thread clock; epoch changes on device creation/reset (including address reuse).
// Measure completed successful Present intervals, not device-lost retry calls.
struct PresentTelemetry {
  std::uint64_t epoch=0;
  std::int64_t start=0;
  unsigned intervals=0;
  bool active=false;
  PresentSample Record(std::uint64_t current,bool success,std::int64_t now,
                       std::int64_t frequency) noexcept {
    if(!success || !current || frequency<=0 || now<0) {
      active=false; intervals=0; return {};
    }
    if(!active || epoch!=current || now<start) {
      epoch=current; start=now; intervals=0; active=true;
      return {true,0.0}; // Actual dimensions immediately; no FPS estimate yet.
    }
    if(++intervals<300)return {};
    const double seconds=double(now-start)/double(frequency);
    const double fps=seconds>0.01 ? double(intervals)/seconds : 0.0;
    start=now; intervals=0;
    return {true,fps};
  }
};
}
