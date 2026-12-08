#pragma once
#include <cstdint>

namespace hulk::eor::ui {
// Source: SinglePlayer state of the original Xbox OBJECTS.ARC.
// These are serialized method footer IDs, NOT PPC addresses or CRCs of
// unqualified method names. The PC archive adds QuitGame_z in this state.
enum class FrontendEvent : uint8_t { None, Enter, Leave, Select, Previous, Next };
inline constexpr FrontendEvent OriginalFrontendEvent(uint32_t symbol) noexcept {
  switch(symbol) {
    case 0xb519fdd6u:return FrontendEvent::Enter;
    case 0xb138b5c5u:return FrontendEvent::Leave;
    case 0xfdd0ba95u:return FrontendEvent::Select;
    case 0x186acb19u:return FrontendEvent::Previous;
    case 0x2e7a1b31u:return FrontendEvent::Next;
    default:return FrontendEvent::None;
  }
}
enum class FrontendExitMode : uint8_t { Idle, Selected, Confirm };
enum class FrontendBoundary : uint8_t { None, First, Last };
enum class FrontendExitKey : uint8_t { None, Escape, Yes, No, Select, Previous, Next };
// UI_Notify's Accept and Decline are direct commands, not confirmation
// of the host's highlighted row. The authored PC Accept key must invoke
// Yes even when the default highlighted row is No.
inline constexpr FrontendExitKey RouteFrontendNotificationKey(uint32_t edges) noexcept {
  if(edges&1u)return FrontendExitKey::Escape;
  if(edges&4u)return FrontendExitKey::No;
  if(edges&2u)return FrontendExitKey::Yes;
  if(edges&8u)return FrontendExitKey::Select;
  if(edges&16u)return FrontendExitKey::Previous;
  if(edges&32u)return FrontendExitKey::Next;
  return FrontendExitKey::None;
}
// A fresh first-down event is valid even if a previous action's key
// has not yet been sampled released. Only the inherited hold is blocked.
inline constexpr bool FrontendReleaseBlocks(uint32_t held,uint32_t edges) noexcept {
  return held!=0u && edges==0u;
}
// The confirmed native title owns Return/Space. Return must not fall
// through as legacy Start while an original UI row is being selected.
// Keep held repeats neutral and send exactly one Select pulse.
enum class FrontendTitleSelect : uint8_t { Unhandled, Neutral, RetailSelect, NativeExitSelect };
constexpr FrontendTitleSelect RouteFrontendTitleSelect(FrontendExitMode mode,
    uint32_t held_or_queued,uint32_t edges) noexcept {
  if(mode==FrontendExitMode::Confirm || !(held_or_queued&8u) || (edges&1u))
    return FrontendTitleSelect::Unhandled;
  if(!(edges&8u))return FrontendTitleSelect::Neutral;
  return mode==FrontendExitMode::Selected ? FrontendTitleSelect::NativeExitSelect :
      FrontendTitleSelect::RetailSelect;
}
// Original PC HULK.EXE (SHA256 6d71e479...b233):
// 004D9D50 submits (0,1,F0C1B7AA,6D795CC6,004D8F40,0,0).
// 004DDC10 creates a 0x24-byte request; 004DD7D0 selects the
// UIWidget_Notification template ADC7B280 for request argument 1.
// 004DD8E0 records response 0, 004DD920 records response 1 for type 0.
// 004DDAB0 sets the completion guard before invoking callback(result,context).
// 004D8F40 calls USER32 PostQuitMessage(0) iff result == 0.
// The title adapter below maps PC input to these recovered result codes;
// it does not claim to implement the original notification widget lifecycle.
inline constexpr uint32_t kOriginalPcQuitTextId=0xf0c1b7aau;
inline constexpr uint32_t kOriginalPcQuitTextGroup=0x6d795cc6u;
inline constexpr uint32_t kOriginalPcQuitNotificationDefinition=0xadc7b280u;
enum class OriginalPcQuitResult : uint32_t { Accept=0u, Cancel=1u };
inline constexpr bool OriginalPcQuitCallbackRequestsExit(uint32_t result) noexcept {
  return result==0u;
}
struct FrontendExitDecision { bool consume=false, repaint=false, close=false; };
class FrontendExitState {
 public:
  constexpr FrontendExitMode Mode() const noexcept {return mode_;}
  constexpr bool Yes() const noexcept {return yes_;}
  constexpr void Reset() noexcept {
    mode_=FrontendExitMode::Idle;anchor_=FrontendBoundary::None;yes_=false;
  }
  constexpr FrontendExitDecision Handle(FrontendEvent event,FrontendBoundary boundary) noexcept {
    if(event==FrontendEvent::Leave || event==FrontendEvent::Enter){Reset();return {};}
    if(mode_==FrontendExitMode::Confirm) {
      if(event==FrontendEvent::Previous)return Key(FrontendExitKey::Previous);
      if(event==FrontendEvent::Next)return Key(FrontendExitKey::Next);
      if(event==FrontendEvent::Select)return Key(FrontendExitKey::Select);
      return {};
    }
    if(mode_==FrontendExitMode::Selected) {
      if(event==FrontendEvent::Select)return Key(FrontendExitKey::Select);
      if(event==FrontendEvent::Previous || event==FrontendEvent::Next) {
        // The retail selector never moved. Return toward the anchor without
        // dispatch; moving away resumes the original wrap-around action.
        const bool toward=(anchor_==FrontendBoundary::First && event==FrontendEvent::Next) ||
                          (anchor_==FrontendBoundary::Last && event==FrontendEvent::Previous);
        Reset();return {toward,true,false};
      }
      return {};
    }
    if((boundary==FrontendBoundary::Last && event==FrontendEvent::Next) ||
       (boundary==FrontendBoundary::First && event==FrontendEvent::Previous)) {
      anchor_=boundary;mode_=FrontendExitMode::Selected;return {true,true,false};
    }
    return {};
  }
  constexpr bool HoverExit(bool on) noexcept {
    if(mode_==FrontendExitMode::Confirm)return false;
    if(on && mode_==FrontendExitMode::Idle){
      mode_=FrontendExitMode::Selected;anchor_=FrontendBoundary::Last;return true;
    }
    if(!on && mode_==FrontendExitMode::Selected){Reset();return true;}
    return false;
  }
  constexpr FrontendExitDecision Key(FrontendExitKey key) noexcept {
    if(key==FrontendExitKey::Escape) {
      if(mode_==FrontendExitMode::Confirm){Reset();return {true,true,false};}
      mode_=FrontendExitMode::Confirm;yes_=false;return {true,true,false};
    }
    if(mode_==FrontendExitMode::Selected && key==FrontendExitKey::Select) {
      mode_=FrontendExitMode::Confirm;yes_=false;return {true,true,false};
    }
    if(mode_!=FrontendExitMode::Confirm)return {};
    if(key==FrontendExitKey::Previous || key==FrontendExitKey::Next) {
      // The actual Brief paints YES above NO. Previous/Up selects YES.
      yes_=key==FrontendExitKey::Previous;return {true,true,false};
    }
    if(key==FrontendExitKey::Yes || key==FrontendExitKey::No || key==FrontendExitKey::Select) {
      const auto result=(key==FrontendExitKey::Yes || (key==FrontendExitKey::Select && yes_)) ?
          OriginalPcQuitResult::Accept : OriginalPcQuitResult::Cancel;
      Reset();return {true,true,OriginalPcQuitCallbackRequestsExit(static_cast<uint32_t>(result))};
    }
    return {};
  }
 private:
  FrontendExitMode mode_=FrontendExitMode::Idle;
  FrontendBoundary anchor_=FrontendBoundary::None;
  bool yes_=false;
};
// Held physical keys require a neutral sample after focus/initial entry.
// A fresh non-repeat WM_KEYDOWN is an independent edge: the real Win32
// owner clears the pending queue at WM_KILLFOCUS/WM_ACTIVATEAPP loss.
// Holding Escape alone never opens and cancels the same dialog.
class FrontendExitEdges {
 public:
  void Reset() noexcept {previous_=0;armed_=false;}
  uint32_t Poll(uint32_t keys,bool focused,bool queued_escape=false) noexcept {
    return PollQueued(keys,focused,queued_escape?1u:0u);
  }
  // For the authenticated PC settings owner, keyboard events come only
  // from non-repeat Win32 messages. An asynchronous key sample can lead
  // WM_KEYDOWN by one game poll, so using both creates duplicate actions.
  uint32_t PollMenu(uint32_t mouse_held,bool focused,uint32_t queued) noexcept {
    return PollQueued(mouse_held,focused,queued);
  }
  uint32_t PollQueued(uint32_t keys,bool focused,uint32_t queued) noexcept {
    if(!focused){Reset();return 0;}
    // A real WM_KEYDOWN may be followed by WM_KEYUP before the next
    // original game poll. Consume that short tap without inventing a
    // held key or losing the neutral-sample protection on focus changes.
    if(!armed_){
      if(!keys || queued)armed_=true;
      previous_=keys;
      // The Win32 queue is cleared at focus loss. A newly queued Escape
      // must not disappear just because the original title was attached
      // after the preceding input poll.
      return queued;
    }
    const auto edges=(keys&~previous_) | queued;
    previous_=keys;return edges;
  }
 private:
  uint32_t previous_=0;
  bool armed_=false;
};
} // namespace hulk::eor::ui
