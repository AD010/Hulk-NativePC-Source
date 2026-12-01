#pragma once
namespace hulkpc {
struct StateBlockRecording {
  bool active = false;
  void Begin(bool succeeded) noexcept { if(succeeded) active=true; }
  void End(bool succeeded) noexcept { if(succeeded) active=false; }
  bool AllowsOverrides(bool hooksReady) const noexcept {
    return hooksReady && !active;
  }
};
}
