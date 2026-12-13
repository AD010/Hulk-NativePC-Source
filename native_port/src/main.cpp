// incredible_hulk - ReXGlue Recompiled Project

#include "generated/default/incredible_hulk_init.h"

#include "incredible_hulk_app.h"

namespace hulk {
const char* BuildSourceRevision() noexcept {
#ifdef HULK_SOURCE_REVISION
  return HULK_SOURCE_REVISION;
#else
  return "unknown";
#endif
}
}

#if defined(_WIN32) && defined(HULK_EOR_ONLY)
#include "eor_native_startup.h"
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>
#include <rex/system/interfaces/graphics.h>
#include <utility>

REXCVAR_DEFINE_BOOL(hulk_eor_exclusive_vulkan,false,"Hulk/Graphics",
                    "Start with the independent Win32 EoR Vulkan presenter (requires restart)");
REXCVAR_DEFINE_INT32(hulk_guest_swap_fps_cap, 0, "Hulk/Performance",
                     "Maximum XDK VdSwap rate, 0 means no additional pacing");

namespace hulk {
void GameWindowRegisterNativeWindow(void* handle) noexcept;
void GameWindowUnregisterNativeWindow(void* handle) noexcept;
// Transitional launcher adapter only. The native host itself no longer
// imports the SDK window, graphics interface, logging or cvar headers.
bool EorInitialize(rex::system::IGraphicsSystem* graphics,
    rex::ui::Window* window,const std::filesystem::path& cache,
    const std::filesystem::path& source_root) {
  if(!graphics || !window || graphics->has_presentation() || graphics->presenter() ||
     graphics->provider()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] independent host requires provider-free guest sync and sole presentation ownership");
    return false;
  }
  auto* ui=&window->app_context();
  NativeEorStartupServices services{
      []{rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");},
      [window]{return window->GetNativeWindowHandle();},
      [graphics]{return graphics->SetHostRendering(false);},
      [ui](std::function<void()> task){return ui->CallInUIThreadDeferred(std::move(task));},
      [](void* handle){GameWindowRegisterNativeWindow(handle);},
      [](void* handle){GameWindowUnregisterNativeWindow(handle);},
      [](bool error,const char* message){
        if(error) { REXLOG_ERROR("{}",message); }
        else { REXLOG_INFO("{}",message); }
      },
      []{rex::cvar::SetFlagByName("hulk_eor_xdk_capture","false");}};
  return StartNativeEorHost(std::move(services),cache,source_root);
}
}
#endif

REX_DEFINE_APP(incredible_hulk, IncredibleHulkApp::Create)
