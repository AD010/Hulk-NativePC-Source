#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <objbase.h>

#include "app/app.h"
#include "core/log.h"
#include "eor_native_startup.h"
#include "eor_native_archive_source.h"
#include "native_game_data_root_store.h"
#include "eor_xdk_hook_bridge.h"
#include "xex_guest_runtime_api.h"
#include "launcher/native_input_map.h"
#include "hulk_native_input.h"
#include "native_pc_options_store.h"
#include <rex/cvar.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <stdexcept>
#include <utility>

namespace hulk {
void GameWindowRegisterNativeWindow(void* handle) noexcept;
void GameWindowUnregisterNativeWindow(void* handle) noexcept;
}

namespace hulk::xexrecomp {
namespace {
constexpr UINT kEorDispatchMessage = WM_APP + 0x357u;
std::atomic<HWND> g_window{nullptr};
std::mutex g_dispatch_mutex;
std::deque<std::function<void()>> g_dispatch_queue;
std::atomic<bool> g_started{false};
std::atomic<bool> g_stopping{false};

std::wstring WidenStartupMessage(std::string_view message) noexcept {
    try {
        if(message.empty() || message.size()>4096u)return {};
        const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,
            message.data(),static_cast<int>(message.size()),nullptr,0);
        if(count<=0)return {};
        std::wstring result(static_cast<size_t>(count),L'\\0');
        if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,
            message.data(),static_cast<int>(message.size()),result.data(),count)!=count)
            return {};
        return result;
    } catch(...) {return {};}
}

[[noreturn]] void FailStartup(HWND hwnd,const wchar_t* reason) noexcept {
    OutputDebugStringW(reason);
    OutputDebugStringW(L"\\n");
    if(hwnd)MessageBoxW(hwnd,reason,L"The Incredible Hulk — Native Renderer",MB_OK|MB_ICONERROR);
    (void)HulkXexRuntimeDisableHostServicesV1();
    (void)HulkNativeDisableXexHostServicesV1();
    ExitProcess(0xE0u);
}

std::filesystem::path CacheDirectory() {
    PWSTR raw=nullptr;
    const HRESULT hr=SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_CREATE,nullptr,&raw);
    if(FAILED(hr)||!raw) {
        if(raw)CoTaskMemFree(raw);
        throw std::runtime_error("Windows LocalAppData path unavailable for NativePC Vulkan cache");
    }
    std::filesystem::path root(raw);
    CoTaskMemFree(raw);
    root/=L"SEGA";
    root/=L"The Incredible Hulk";
    root/=L"NativePC";
    root/=L"Cache";
    std::error_code ec;
    std::filesystem::create_directories(root,ec);
    if(ec||!std::filesystem::is_directory(root,ec)||ec)
        throw std::runtime_error("NativePC Vulkan cache directory could not be created");
    return root;
}

bool PostToWindow(std::function<void()> task) noexcept {
    const HWND hwnd=g_window.load(std::memory_order_acquire);
    if(!hwnd||!task||!IsWindow(hwnd))return false;
    try {
        {
            std::lock_guard<std::mutex> lock(g_dispatch_mutex);
            g_dispatch_queue.push_back(std::move(task));
        }
        if(PostMessageW(hwnd,kEorDispatchMessage,0,0))return true;
        std::lock_guard<std::mutex> lock(g_dispatch_mutex);
        g_dispatch_queue.clear();
    } catch(...) { return false; }
    return false;
}

void DrainWindowTasks() noexcept {
    std::deque<std::function<void()>> pending;
    {
        std::lock_guard<std::mutex> lock(g_dispatch_mutex);
        pending.swap(g_dispatch_queue);
    }
    for(auto& task:pending) {
        try { if(task)task(); }
        catch(...) { LOGE("Hulk EoR window task threw; task discarded"); }
    }
}

void DisableBridge() noexcept {
    if(g_stopping.exchange(true,std::memory_order_acq_rel))return;
    native_input::Shutdown();
    // Stop accepting new guest calls first; HostServicesState waits for any
    // callback already inside the EoR capture bridge before the renderer dies.
    (void)HulkXexRuntimeDisableHostServicesV1();
    (void)HulkNativeDisableXexHostServicesV1();
    hulk::eor::xdk::StopExclusiveEorFrames();
    hulk::eor::xdk::ClearOriginalEorGameAssetRoot();
    g_started.store(false,std::memory_order_release);
}

std::string CurrentResolution() {
    const auto& settings=app::Get();
    if(!settings.width||!settings.height)return "Desktop";
    return std::to_string(settings.width)+"x"+std::to_string(settings.height);
}
bool ParseResolution(std::string_view value,uint32_t& width,uint32_t& height) noexcept {
    if(value=="Desktop"){width=height=0;return true;}
    const auto x=value.find_first_of("xX");
    if(x==std::string_view::npos)return false;
    uint32_t w=0,h=0;
    const auto a=std::from_chars(value.data(),value.data()+x,w);
    const auto b=std::from_chars(value.data()+x+1,value.data()+value.size(),h);
    if(a.ec!=std::errc{}||a.ptr!=value.data()+x||
       b.ec!=std::errc{}||b.ptr!=value.data()+value.size()||
       w<320u||w>16384u||h<200u||h>16384u)return false;
    width=w;height=h;return true;
}

std::string Utf8Path(const std::filesystem::path& path) {
    const auto value=path.generic_u8string();
    return std::string(reinterpret_cast<const char*>(value.data()),value.size());
}

std::optional<std::filesystem::path> VerifyOriginalEorAssetRoot(
    std::filesystem::path candidate,const std::filesystem::path& exe) noexcept {
    try {
        if(candidate.empty())return {};
        std::error_code error;
        if(std::filesystem::is_regular_file(candidate,error) && !error)
            candidate=candidate.parent_path();
        if(candidate.is_relative())candidate=exe/candidate;
        const auto absolute=std::filesystem::absolute(candidate,error);
        if(!error)candidate=absolute.lexically_normal();
        // This is the authoritative USA-family test: the source index digest,
        // original Models/Textures resource census and physical ARC ranges all
        // have to agree. A folder name or a bare INDEX.IND is not sufficient.
        if(!hulk::eor::source::FindGraphicsArchives(candidate))return {};
        return candidate;
    } catch(...) {return {};}
}

void PersistOriginalEorAssetRoot(const std::filesystem::path& root) noexcept {
    try {
        const auto encoded=Utf8Path(root);
        if(!rex::cvar::SetFlagByName("game_data_root",encoded))
            LOGW("[HULK/EOR-ASSETS] live game_data_root CVar could not be updated");
        const auto config=app::ExeDir()/L"incredible_hulk.toml";
        if(!hulk::assets::config::SaveGameDataRoot(config,root))
            LOGW("[HULK/EOR-ASSETS] selected USA graphics root is valid but could not be saved to incredible_hulk.toml");
    } catch(...) {
        LOGW("[HULK/EOR-ASSETS] selected USA graphics root is valid but its config update failed");
    }
}

std::optional<std::filesystem::path> ResolveOriginalEorAssetRoot(HWND hwnd) {
    const auto exe=app::ExeDir();
    std::filesystem::path configured;
    try {
        const auto value=rex::cvar::Query<std::string>("game_data_root");
        if(!value.empty())
            configured=std::filesystem::path(std::u8string(value.begin(),value.end()));
    } catch(const std::exception& error) {
        LOGW("[HULK/EOR-ASSETS] could not read configured game_data_root: %s",error.what());
    }
    const std::array candidates{
        configured,
        exe/L"assets",
        exe/L"game",
        exe
    };
    for(size_t i=0;i<candidates.size();++i) {
        if(candidates[i].empty())continue;
        if(auto verified=VerifyOriginalEorAssetRoot(candidates[i],exe)) {
            const auto path=Utf8Path(*verified);
            LOGR("[HULK/EOR-ASSETS] authenticated original USA graphics archives: %s",path.c_str());
            PersistOriginalEorAssetRoot(*verified);
            return verified;
        }
        if(i==0 && !configured.empty()) {
            const auto path=Utf8Path(candidates[i]);
            LOGW("[HULK/EOR-ASSETS] configured game_data_root has no matching USA graphics archive family: %s",
                 path.c_str());
        }
    }

    // Direct NativePC packages deliberately do not bundle DATA/ARC/IND.
    // Ask for an actual original index and validate the complete archive family;
    // do not assume that a directory called "assets" exists beside the EXE.
    std::array<wchar_t,32768> selected{};
    const wchar_t filter[]=L"Original USA index files (*.ind)\0*.ind\0All files (*.*)\0*.*\0\0";
    OPENFILENAMEW request{};
    request.lStructSize=sizeof(request);
    request.hwndOwner=hwnd;
    request.lpstrFilter=filter;
    request.lpstrFile=selected.data();
    request.nMaxFile=static_cast<DWORD>(selected.size());
    request.lpstrTitle=L"Select the original USA EoR INDEX.IND or indexXBOX360.ind";
    request.lpstrInitialDir=exe.c_str();
    request.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(!GetOpenFileNameW(&request)) {
        const DWORD error=CommDlgExtendedError();
        if(error)LOGE("[HULK/EOR-ASSETS] Windows index-file picker failed: common-dialog error %lu",error);
        else LOGW("[HULK/EOR-ASSETS] no original USA graphics archive index was selected");
        return {};
    }

    const std::filesystem::path selected_index(selected.data());
    auto parent=selected_index.parent_path();
    for(unsigned depth=0;depth<8u && !parent.empty();++depth) {
        if(auto verified=VerifyOriginalEorAssetRoot(parent,exe)) {
            const auto path=Utf8Path(*verified);
            LOGR("[HULK/EOR-ASSETS] selected and authenticated original USA graphics archives: %s",
                 path.c_str());
            PersistOriginalEorAssetRoot(*verified);
            return verified;
        }
        const auto next=parent.parent_path();
        if(next==parent)break;
        parent=next;
    }
    const auto bad_path=Utf8Path(selected_index);
    LOGE("[HULK/EOR-ASSETS] selected index has no matching authenticated MODELS.ARC/TEXTURES.ARC family: %s",
         bad_path.c_str());
    MessageBoxW(hwnd,
        L"The selected index is not a supported original USA EoR index, or its matching MODELS.ARC and TEXTURES.ARC files are missing. Select an index from the original USA game-data family.",
        L"The Incredible Hulk — Original USA Game Data",MB_OK|MB_ICONERROR);
    return {};
}
} // namespace

void OnNativeWindow(void* native_window) {
    const HWND hwnd=static_cast<HWND>(native_window);
    if(!hwnd||!IsWindow(hwnd))FailStartup(hwnd,L"XEXRecomp did not provide a valid Win32 game window.");
    if(g_started.load(std::memory_order_acquire))return;
    g_window.store(hwnd,std::memory_order_release);
    g_stopping.store(false,std::memory_order_release);
    if(!native_input::Initialize(hwnd))
        LOGW("[HULK/INPUT] Raw Input initialization failed; keyboard input remains available");

    HulkXexHostServicesV1 host_services{};
    if(HulkNativeBuildXexHostServicesV1(&host_services)!=HULK_XEX_BRIDGE_OK)
        FailStartup(hwnd,L"Unable to create the versioned XEX-to-EoR host service table.");
    if(HulkXexRuntimeInstallHostServicesV1(&host_services)!=HULK_XEX_BRIDGE_OK)
        FailStartup(hwnd,L"Unable to install the XEX-to-EoR host service table.");

    try {
        std::string startup_failure;
        NativeEorStartupServices services{
            [] {
                if(HulkNativeEnableXexHostServicesV1()!=HULK_XEX_BRIDGE_OK)
                    throw std::runtime_error("XEX direct EoR capture activation failed");
            },
            [hwnd] { return static_cast<void*>(hwnd); },
            // GameInfo::window is called before kernel::Boot. The XEX
            // D3D HLE cannot have created its presentation backend yet;
            // all later source Draw/Present calls are intercepted by the
            // installed host-services table and the EoR swapchain is sole.
            [] { return true; },
            &PostToWindow,
            [](void* window) { hulk::GameWindowRegisterNativeWindow(window); },
            [](void* window) { hulk::GameWindowUnregisterNativeWindow(window); },
            [&startup_failure](bool error,const char* message) {
                if(!message)return;
                if(error) {
                    try {startup_failure=message;} catch(...) {}
                    LOGE("[HULK/EOR-XEX] %s",message);
                } else {
                    LOGR("[HULK/EOR-XEX] %s",message);
                }
            },
            [] {
                (void)HulkXexRuntimeDisableHostServicesV1();
                (void)HulkNativeDisableXexHostServicesV1();
            }
        };
        const auto cache=CacheDirectory();
        const auto assets=ResolveOriginalEorAssetRoot(hwnd);
        if(!assets)
            FailStartup(hwnd,L"Original USA game data was not found or could not be verified. Select the original USA index and keep its matching MODELS.ARC/TEXTURES.ARC files together.");
        hulk::eor::xdk::InstallOriginalEorGameAssetRoot(*assets);
        const auto source=app::ExeDir()/L"eor_offline";
        if(!hulk::StartNativeEorHost(std::move(services),cache,source)) {
            auto detail=WidenStartupMessage(startup_failure);
            if(detail.empty())
                detail=L"Original EoR Vulkan startup failed without a detailed diagnostic. The game will not fall back to the XEX GPU backend.";
            FailStartup(hwnd,detail.c_str());
        }
        g_started.store(true,std::memory_order_release);
        LOGR("[HULK/EOR-XEX] standalone EoR Vulkan host owns the Win32 window before USA guest boot");
    } catch(const std::exception& e) {
        OutputDebugStringA(e.what());
        FailStartup(hwnd,L"Native EoR Vulkan host initialization failed. See the game log.");
    } catch(...) {
        FailStartup(hwnd,L"Native EoR Vulkan host initialization failed with an unknown exception.");
    }
}

bool ApplyNativePcOption(std::string_view key,std::string_view value) noexcept {
    try {
        auto& settings=app::Get();
        if(key=="hulk_guest_swap_fps_cap") {
            uint32_t cap=0;
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),cap);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||
               !(cap==0u||cap==1u||cap==30u||cap==60u||cap==90u||
                 cap==120u||cap==144u||cap==165u||cap==240u))return false;
            settings.fps_cap=cap;
            return true;
        }
        if(key=="vsync") {
            if(value!="true"&&value!="false")return false;
            settings.vsync=value=="true";
            return true;
        }
        if(key=="display_mode") {
            if(value=="Windowed") {
                if(!rex::cvar::SetFlagByName("fullscreen",false)||
                   !rex::cvar::SetFlagByName("fullscreen_exclusive",false))return false;
                settings.display_mode=app::DisplayMode::Windowed;
            } else if(value=="Borderless") {
                if(!rex::cvar::SetFlagByName("fullscreen",true)||
                   !rex::cvar::SetFlagByName("fullscreen_exclusive",false))return false;
                settings.display_mode=app::DisplayMode::Borderless;
            } else if(value=="Exclusive") {
                if(!rex::cvar::SetFlagByName("fullscreen",true)||
                   !rex::cvar::SetFlagByName("fullscreen_exclusive",true))return false;
                settings.display_mode=app::DisplayMode::Fullscreen;
            } else return false;
            // The existing NativePC config was atomically persisted by the menu action.

            app::ApplyDisplay();
            return true;
        }
        if(key=="fullscreen"||key=="fullscreen_exclusive") {
            if(value!="true"&&value!="false")return false;
            const bool fullscreen=rex::cvar::Query<bool>("fullscreen");
            const bool exclusive=rex::cvar::Query<bool>("fullscreen_exclusive");
            settings.display_mode=!fullscreen?app::DisplayMode::Windowed:
                (exclusive?app::DisplayMode::Fullscreen:app::DisplayMode::Borderless);
            // The existing NativePC config was atomically persisted by the menu action.

            app::ApplyDisplay();
            return true;
        }
        return true;
    } catch(...) {
        return false;
    }
}

bool OnNativeMessage(void* native_window,uint32_t message,uintptr_t wparam,intptr_t lparam,intptr_t* result) {
    (void)wparam;(void)lparam;
    if(native_input::HandleMessage(static_cast<HWND>(native_window),message,
                                   static_cast<WPARAM>(wparam),static_cast<LPARAM>(lparam))) {
        if(result)*result=0;
        return true;
    }
    if(message==kEorDispatchMessage) {
        DrainWindowTasks();
        if(result)*result=0;
        return true;
    }
    if(message==WM_DESTROY)DisableBridge();
    return false;
}
} // namespace hulk::xexrecomp

namespace hulk::eor::xdk {
OriginalSourceCall CompiledSourceCall(uint32_t guest) noexcept {
    switch(guest) {
      case HULK_XEX_D3DDEVICE_DRAW_VERTICES:return OriginalSourceCall::DrawVertices;
      case HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES:return OriginalSourceCall::DrawIndexedVertices;
      case HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP:return OriginalSourceCall::DrawVerticesUP;
      case HULK_XEX_D3DDEVICE_END_VERTICES:return OriginalSourceCall::EndVertices;
      case HULK_XEX_D3DDEVICE_SET_RENDER_TARGET:return OriginalSourceCall::SetRenderTarget;
      case HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE:return OriginalSourceCall::SetDepthStencilSurface;
      case HULK_XEX_D3DDEVICE_CLEAR_F:return OriginalSourceCall::ClearF;
      case HULK_XEX_D3DDEVICE_RESOLVE:return OriginalSourceCall::Resolve;
      case HULK_XEX_D3DDEVICE_BEGIN_TILING:return OriginalSourceCall::BeginTiling;
      case HULK_XEX_D3DDEVICE_END_TILING:return OriginalSourceCall::EndTiling;
      case HULK_XEX_D3DDEVICE_SWAP:return OriginalSourceCall::Present;
      default:return OriginalSourceCall::None;
    }
}
} // namespace hulk::eor::xdk

namespace hulk {
namespace {
std::atomic<HWND> g_hulk_window{nullptr};
}
void GameWindowRegisterNativeWindow(void* handle) noexcept { g_hulk_window.store(static_cast<HWND>(handle)); }
void GameWindowUnregisterNativeWindow(void* handle) noexcept {
    if(g_hulk_window.load()==static_cast<HWND>(handle))g_hulk_window.store(nullptr);
}
bool GameWindowRequestClose() {
    const auto hwnd=g_hulk_window.load();
    return hwnd&&PostMessageW(hwnd,WM_CLOSE,0,0)!=FALSE;
}
bool GameWindowNativeMenuPointer(float& x,float& y) {
    const HWND hwnd=g_hulk_window.load();
    if(!hwnd||GetForegroundWindow()!=hwnd||!IsWindowVisible(hwnd))return false;
    POINT p{};if(!GetCursorPos(&p)||!ScreenToClient(hwnd,&p))return false;
    x=static_cast<float>(p.x);y=static_cast<float>(p.y);return true;
}
void GameWindowPublishNativeViewport(uint32_t width,uint32_t height,uint32_t source_width,uint32_t source_height) noexcept {
    (void)source_width;(void)source_height;
    (void)width;(void)height;(void)source_width;(void)source_height;
}
void NativeInputSetMenuPointerActive(bool active) { (void)active; }
uint32_t NativeInputPcMenuHeld() {
    uint32_t keys=0;
    if(GetAsyncKeyState(VK_UP)&0x8000)keys|=input::Up;
    if(GetAsyncKeyState(VK_DOWN)&0x8000)keys|=input::Down;
    if(GetAsyncKeyState(VK_LEFT)&0x8000)keys|=input::Left;
    if(GetAsyncKeyState(VK_RIGHT)&0x8000)keys|=input::Right;
    if(GetAsyncKeyState(VK_SPACE)&0x8000)keys|=input::Space;
    if(GetAsyncKeyState(VK_RETURN)&0x8000)keys|=input::Enter;
    if(GetAsyncKeyState(VK_ESCAPE)&0x8000)keys|=input::E;
    return keys;
}
uint32_t NativeInputPcMenuMouseHeld() {
    uint32_t keys=0;
    if(GetAsyncKeyState(VK_LBUTTON)&0x8000)keys|=input::MouseLeft;
    if(GetAsyncKeyState(VK_RBUTTON)&0x8000)keys|=input::MouseRight;
    if(GetAsyncKeyState(VK_MBUTTON)&0x8000)keys|=input::MouseMiddle;
    return keys;
}
std::string GameWindowNextResolution(std::string_view current,bool forward) {
    static constexpr std::string_view modes[]={"Desktop","1280x720","1600x900","1920x1080","2560x1440","2560x1600","3840x2160"};
    size_t index=0;
    for(size_t i=0;i<std::size(modes);++i)if(modes[i]==current){index=i;break;}
    index=forward?(index+1)%std::size(modes):(index+std::size(modes)-1)%std::size(modes);
    return std::string(modes[index]);
}
bool GameWindowQueueResolution(std::string_view value) {
    uint32_t width=0,height=0;
    if(value!="Desktop") {
        const auto x=value.find_first_of("xX");
        if(x==std::string_view::npos)return false;
        const auto a=std::from_chars(value.data(),value.data()+x,width);
        const auto b=std::from_chars(value.data()+x+1,value.data()+value.size(),height);
        if(a.ec!=std::errc{}||a.ptr!=value.data()+x||
           b.ec!=std::errc{}||b.ptr!=value.data()+value.size()||
           width<320u||width>16384u||height<200u||height>16384u)return false;
    }
    const std::string next_width=std::to_string(width),next_height=std::to_string(height);
    const std::string old_width=rex::cvar::GetValueByName("window_width");
    const std::string old_height=rex::cvar::GetValueByName("window_height");
    if(old_width.empty()||old_height.empty()||
       !rex::cvar::SetFlagByName("window_width",next_width))return false;
    if(!rex::cvar::SetFlagByName("window_height",next_height)) {
        (void)rex::cvar::SetFlagByName("window_width",old_width);
        return false;
    }
    auto& settings=app::Get();
    settings.width=width;settings.height=height;
    // The original PC menu has already committed both dimensions through the
    // atomic NativePC options store. Do not truncate/rewrite the TOML here.
    app::ApplyDisplay();return true;
}
bool GameWindowResolutionPending(std::string_view value) {
    const auto& settings=app::Get();
    const std::string current=(!settings.width||!settings.height)?"Desktop":
        std::to_string(settings.width)+"x"+std::to_string(settings.height);
    return current==value;
}
} // namespace hulk
