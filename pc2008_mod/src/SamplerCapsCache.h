#pragma once
namespace hulkpc {
// Cache only a successful snapshot for a fixed hardware processing device.
// Mixed/software devices retain live queries. Reset replaces the snapshot.
template<class Caps> struct SamplerCapsCache {
  Caps value{};
  bool usable=false;
  void Update(bool fixedHardware,bool querySucceeded,const Caps& caps) noexcept {
    usable=fixedHardware && querySucceeded;
    value=usable ? caps : Caps{};
  }
  bool CopyTo(Caps& out) const noexcept {
    if(!usable)return false;
    out=value;
    return true;
  }
};
}
