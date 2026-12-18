#include "app/app.h"
#include "core/log.h"
#include "hulk_native_input.h"
#include "native_pc_options_store.h"
#include <rex/cvar.h>
#include <toml++/toml.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace hulk::xexrecomp {
void OnNativeWindow(void* hwnd);
bool OnNativeMessage(void* hwnd,uint32_t message,uintptr_t wparam,intptr_t lparam,intptr_t* result);
}

namespace {
bool IsHostOwnedSetting(std::string_view key) noexcept;

std::string QuoteTomlString(std::string_view value) {
    std::string out="\"";
    for(unsigned char ch:value) {
        switch(ch) {
          case '"':out+="\\\"";break;
          case '\\':out+="\\\\";break;
          case '\b':out+="\\b";break;
          case '\f':out+="\\f";break;
          case '\n':out+="\\n";break;
          case '\r':out+="\\r";break;
          case '\t':out+="\\t";break;
          default:
            if(ch<0x20u)throw std::invalid_argument("control character in NativePC TOML string");
            out.push_back(static_cast<char>(ch));break;
        }
    }
    out.push_back('"');
    return out;
}

void LoadNativePcSettings(const void* opaque) {
    const auto* table=static_cast<const toml::table*>(opaque);
    if(!table)return;
    for(const auto& [key,node]:*table) {
        const std::string name(key.str());
        if(IsHostOwnedSetting(name))continue;
        std::string raw;
        if(node.is_boolean())raw=node.as_boolean()->get()?"true":"false";
        else if(node.is_integer())raw=std::to_string(node.as_integer()->get());
        else if(node.is_floating_point()) {
            char buffer[64]{};
            const double number=node.as_floating_point()->get();
            const auto result=std::to_chars(buffer,buffer+sizeof(buffer),number,
                std::chars_format::general,std::numeric_limits<double>::max_digits10);
            if(result.ec!=std::errc{}) {
                LOGW("[HULK/SETTINGS] could not encode numeric option %s",name.c_str());
                continue;
            }
            raw.assign(buffer,result.ptr);
        } else if(node.is_string())raw=QuoteTomlString(node.as_string()->get());
        else {
            LOGW("[HULK/SETTINGS] ignored non-scalar option %s",name.c_str());
            continue;
        }
        if(!rex::cvar::DefineFromToml(name,raw))
            LOGW("[HULK/SETTINGS] rejected invalid option %s",name.c_str());
    }
    const auto config=app::ExeDir()/L"incredible_hulk.toml";
    hulk::options::SetLiveConfigPath(config);
    auto& settings=app::Get();
    const int32_t cap=rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap");
    if(cap==0||cap==1||cap==30||cap==60||cap==90||cap==120||cap==144||cap==165||cap==240)
        settings.fps_cap=static_cast<uint32_t>(cap);
    settings.vsync=rex::cvar::Query<bool>("vsync");
    const int32_t width=rex::cvar::Query<int32_t>("window_width");
    const int32_t height=rex::cvar::Query<int32_t>("window_height");
    if(width==0&&height==0) {
        settings.width=settings.height=0;
    } else if(width>=320&&width<=16384&&height>=200&&height<=16384) {
        settings.width=static_cast<uint32_t>(width);
        settings.height=static_cast<uint32_t>(height);
    } else {
        LOGW("[HULK/SETTINGS] invalid physical window dimensions; using desktop size");
        settings.width=settings.height=0;
    }
    const bool fullscreen=rex::cvar::Query<bool>("fullscreen");
    const bool exclusive=rex::cvar::Query<bool>("fullscreen_exclusive");
    settings.display_mode=!fullscreen?app::DisplayMode::Windowed:
        (exclusive?app::DisplayMode::Fullscreen:app::DisplayMode::Borderless);
    LOGR("[HULK/SETTINGS] loaded NativePC configuration: fps_cap=%u vsync=%s size=%ux%u",
        settings.fps_cap,settings.vsync?"true":"false",settings.width,settings.height);
}

bool IsHostOwnedSetting(std::string_view key) noexcept {
    static constexpr std::string_view keys[]={
        "display_mode","width","height","render_percent","fps_cap","renderer",
        "anisotropic_filtering","msaa","async_shaders","custom_textures",
        "dump_textures","texture_dump_format","join_ip","microphone",
        "push_to_talk","audio_output","pause_on_focus_loss","language",
        "player1","player2","player3","player4"
    };
    return std::find(std::begin(keys),std::end(keys),key)!=std::end(keys);
}
bool PersistNativeCvar(std::string_view key) noexcept {
    if(IsHostOwnedSetting(key))return false;
    return key.starts_with("hulk_")||key.starts_with("vulkan_")||
        key.starts_with("audio_")||key=="vsync"||
        key=="fullscreen"||key=="fullscreen_exclusive"||
        key=="window_width"||key=="window_height"||
        key=="game_data_root"||key=="mnk_mode"||
        key=="user_country"||key=="user_language"||
        key=="ignore_thread_affinities"||key=="ignore_thread_priorities"||
        key=="vblank_follows_display";
}

void SaveNativePcSettings(void* opaque) {
    auto* table=static_cast<toml::table*>(opaque);
    if(!table)return;
    try {
        std::lock_guard lock(rex::cvar::ValueBase::Lock());
        for(const auto& [name,value]:rex::cvar::ValueBase::Registry()) {
            if(!value||!PersistNativeCvar(name))continue;
            switch(value->Type()) {
              case rex::cvar::Kind::Boolean:
                table->insert_or_assign(name,value->ToString()=="true");break;
              case rex::cvar::Kind::Integer: {
                const auto text=value->ToString();
                int64_t number=0;
                const auto parsed=std::from_chars(text.data(),text.data()+text.size(),number);
                if(parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size())
                    table->insert_or_assign(name,number);
                break;
              }
              case rex::cvar::Kind::Floating: {
                const auto text=value->ToString();
                char* end=nullptr;
                const double number=std::strtod(text.c_str(),&end);
                if(end==text.c_str()+text.size()&&std::isfinite(number))
                    table->insert_or_assign(name,number);
                break;
              }
              case rex::cvar::Kind::String:
                table->insert_or_assign(name,value->ToString());break;
            }
        }
    } catch(const std::exception& error) {
        LOGW("[HULK/SETTINGS] could not preserve all NativePC options: %s",error.what());
    } catch(...) {
        LOGW("[HULK/SETTINGS] could not preserve all NativePC options");
    }
}
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"The Incredible Hulk",               // window and splash
    .short_title = L"The Incredible Hulk",               // message boxes
    .name = L"The Incredible Hulk",                      // window classes, crash dumps, handover event
    .log = "hulk",                        // log file prefix
    .settings = "incredible_hulk.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Select a matching original USA INDEX.IND or indexXBOX360.ind when prompted; keep its MODELS.ARC and TEXTURES.ARC files in the same data family.",
    .images = {},                          // USA guest image and code are built into this executable
    .options = {},                        // game settings kept in the settings file
    .load = &LoadNativePcSettings,           // resolve the flat NativePC TOML into the direct host CVar registry
    .save = &SaveNativePcSettings,         // retain every NativePC option when the SDK saves window/backend state
    .init = nullptr,                      // after the settings load, before the window and boot
    .loaded = nullptr,                    // image in memory, before its entry point runs
    .window = &hulk::xexrecomp::OnNativeWindow, // install EoR Vulkan before kernel::Boot
    .message = &hulk::xexrecomp::OnNativeMessage, // drain EoR tasks on the Win32 window thread
    .ui = nullptr,                        // ImGui drawing each frame
    .pad = &hulk::xexrecomp::native_input::ApplyPad, // native keyboard/mouse feeds the existing guest XInput ABI
    .rumble = nullptr,                    // changes a rumble before it is set
    .compiler_colours = {},               // first start compiler window, 0xFFRRGGBB as the F10 menu; 0 the default
};
