#pragma once
#include <cstdint>
#include <optional>
#include <cstddef>
namespace hulk::eor::ui {
// One bounded mouse request at a time. Use the original selector and
// original directional/select input, never fabricate a VM return object.
enum class PointerPulse {None,Previous,Next,Select};
struct PointerPoll {bool owns=false;PointerPulse pulse=PointerPulse::None;};
class FrontendPointerNavigation {
 public:
  void Reset() noexcept {target_.reset();click_=false;until_=0;next_=0;hold_=0;pulse_=PointerPulse::None;}
  void Request(size_t row,bool click,uint64_t now) noexcept {
    if(row>=4){Reset();return;}
    if(target_!=row){Reset();target_=row;}
    click_=click_||click;until_=now+1000;
  }
  PointerPoll Poll(size_t current,uint64_t now) noexcept {
    if(!target_ || current>=4 || now>=until_){Reset();return {};}
    // The native selector can acknowledge a directional input before its
    // minimum pulse expires. Release immediately when it reaches (or
    // passes) the requested row; otherwise a repeating original selector
    // can move past the mouse target before the click is dispatched.
    if(now<hold_) {
      const bool reached=(pulse_==PointerPulse::Next && current>=*target_) ||
                         (pulse_==PointerPulse::Previous && current<=*target_);
      if(!reached)return {true,pulse_};
      hold_=now;
      pulse_=PointerPulse::None;
    }
    if(now<next_)return {true,PointerPulse::None};
    if(current==*target_ && !click_){Reset();return {};}
    pulse_=current==*target_?PointerPulse::Select:
      current<*target_?PointerPulse::Next:PointerPulse::Previous;
    if(pulse_==PointerPulse::Select)click_=false;
    hold_=now+75;next_=now+155;
    return {true,pulse_};
  }
 private:
  std::optional<size_t> target_;
  bool click_=false;
  uint64_t until_=0,next_=0,hold_=0;
  PointerPulse pulse_=PointerPulse::None;
};
} // namespace hulk::eor::ui
