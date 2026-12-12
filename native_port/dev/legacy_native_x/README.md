# Legacy NativeX compatibility path

This directory contains the retained, non-production NativeX compatibility adapter and its XDK 6534 profile input. It is kept only for source archaeology, regression coverage and explicitly selected legacy QA builds.

The supported Windows production path is the independent EoR Vulkan path (`HULK_EOR_ONLY=ON`). These files are not part of that path. Do not add them to the default Release target or treat their presence as evidence that the compatibility renderer is supported.

The profile and the old ImGui-based `pc_menu.cpp/.h` debug overlay are used only by the legacy path. `incredible_hulk_app.h` excludes that menu header from `HULK_EOR_ONLY` builds. Its inclusion here makes that boundary visible and keeps compatibility-only implementation out of `native_port/src/`.
