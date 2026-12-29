#pragma once
#include <cstdint>
#include <optional>
#include <cstddef>
namespace hulk::eor::ui {
enum class PointerPulse {None,Previous,Next,Select};
struct PointerPoll {bool owns=false;PointerPulse pulse=PointerPulse::None;};
class FrontendPointerNavigation {
 public:
  void Reset() noexcept {
    target_.reset();click_=false;until_=0;next_=0;hold_=0;
    pulse_=PointerPulse::None;limit_=0;
  }
  void Request(size_t row,bool click,uint64_t now) noexcept {
    Request(row,4u,click,now);
  }
  void Request(size_t row,size_t row_count,bool click,uint64_t now) noexcept {
    if(row_count==0u || row_count>7u || row>=row_count){Reset();return;}
    if(target_!=row || limit_!=row_count) {
      Reset();target_=row;limit_=row_count;
    }
    click_=click_||click;until_=now+1000u;
  }
  PointerPoll Poll(size_t current,uint64_t now) noexcept {
    if(!target_ || limit_==0u || current>=limit_ || now>=until_){Reset();return {};}
    if(now<hold_) {
      const bool reached=(pulse_==PointerPulse::Next && current>=*target_) ||
                         (pulse_==PointerPulse::Previous && current<=*target_) ||
                         (pulse_==PointerPulse::Select && current==*target_);
      if(!reached)return {true,pulse_};
      hold_=now;pulse_=PointerPulse::None;
    }
    if(now<next_)return {true,PointerPulse::None};
    if(current==*target_ && !click_){Reset();return {};}
    pulse_=current==*target_?PointerPulse::Select:
      current<*target_?PointerPulse::Next:PointerPulse::Previous;
    if(pulse_==PointerPulse::Select)click_=false;
    hold_=now+75u;next_=now+155u;
    return {true,pulse_};
  }
 private:
  std::optional<size_t> target_;
  bool click_=false;
  PointerPulse pulse_=PointerPulse::None;
  uint64_t until_=0,next_=0,hold_=0;
  size_t limit_=0;
};
} // namespace hulk::eor::ui
