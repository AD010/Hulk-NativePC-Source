#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <cstdio>
#include <filesystem>
#include <system_error>

// Runs in a non-game executable. The original HULK.EXE fingerprint guard
// must prevent game hooks here; this test checks load/forwarding only.
int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;
    const HMODULE proxy = LoadLibraryW(argv[2]);
    if (!proxy) {
        std::printf("Proxy LoadLibrary error %lu\n", GetLastError());
        return 2;
    }
    using Create = HRESULT (WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    const auto create = reinterpret_cast<Create>(GetProcAddress(proxy, "DirectInput8Create"));
    if (!create) return 3;
    IDirectInput8W* input = nullptr;
    const HRESULT hr = create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION,
                              IID_IDirectInput8W, reinterpret_cast<void**>(&input), nullptr);
    if (FAILED(hr) || !input) {
        std::printf("DirectInput8Create failed: 0x%08lX\n", static_cast<unsigned long>(hr));
        return 4;
    }
    input->Release();
    const HMODULE asi = GetModuleHandleW(L"HulkPC.asi");
    wchar_t loaded[32768]{};
    const DWORD length = asi ? GetModuleFileNameW(asi, loaded, 32768) : 0;
    if (!length || length >= 32768) return 5;
    std::error_code ec;
    if (!std::filesystem::equivalent(loaded, argv[1], ec) || ec) return 6;
    using Init = BOOL (WINAPI*)();
    auto initialize=reinterpret_cast<Init>(GetProcAddress(asi,"HulkPCInitialize"));
    if(!initialize)initialize=reinterpret_cast<Init>(GetProcAddress(asi,"_HulkPCInitialize@0"));
    // An ordinary non-game test must never install the original game hook.
    if(!initialize || initialize()!=FALSE || initialize()!=FALSE)return 7;
    using StandardInit = void (__cdecl*)();
    const auto standard=reinterpret_cast<StandardInit>(GetProcAddress(asi,"InitializeASI"));
    if(!standard)return 8;
    standard();standard();
    if(initialize()!=FALSE)return 9;
    // Leave the proxy loaded until process exit, as in the actual game.
    std::puts("Native x86 ASI loaded by proxy; system DirectInput8Create succeeded.");
    return 0;
}
