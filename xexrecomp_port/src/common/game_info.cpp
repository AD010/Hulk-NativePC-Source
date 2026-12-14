#include "app/app.h"
#include "hulk_native_input.h"

namespace hulk::xexrecomp {
void OnNativeWindow(void* hwnd);
bool OnNativeMessage(void* hwnd,uint32_t message,uintptr_t wparam,intptr_t lparam,intptr_t* result);
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"The Incredible Hulk",               // window and splash
    .short_title = L"The Incredible Hulk",               // message boxes
    .name = L"The Incredible Hulk",                      // window classes, crash dumps, handover event
    .log = "hulk",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xex with its folders beside it.",
    .images = {{"default.xex", "HulkXexNative"}},  // each recompiled xex and its exe, for title launches
    .options = {},                        // game settings kept in the settings file
    .load = nullptr,                      // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = nullptr,                      // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = &hulk::xexrecomp::OnNativeWindow, // install EoR Vulkan before kernel::Boot
    .message = &hulk::xexrecomp::OnNativeMessage, // drain EoR tasks on the Win32 window thread
    .ui = nullptr,                        // ImGui drawing each frame
    .pad = &hulk::xexrecomp::native_input::ApplyPad, // native keyboard/mouse feeds the existing guest XInput ABI
    .rumble = nullptr,                    // changes a rumble before it is set
    .compiler_colours = {},               // first start compiler window, 0xFFRRGGBB as the F10 menu; 0 the default
};
