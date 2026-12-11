#!/usr/bin/env python3
"""Patch the pinned XEXRecomp host for a precompiled, compiler-free runtime."""
import sys
from pathlib import Path

PREBUILT_FUNCTION = r"""bool PrepareGameCode(const GameFiles& game) {
    // This executable and its companion DLL are built together from the authenticated USA image.
    if (Sha1(game.xex) != kImageSha1) {
        MessageBoxW(nullptr,
                    L"This build requires the exact original USA default.xex used to build Hulk.exe.",
                    kGame.short_title, MB_ICONERROR);
        return false;
    }
    if (!game.update.empty()) {
        MessageBoxW(nullptr,
                    L"This prebuilt release does not contain a Title Update game-code DLL. Remove the update and use the matching base USA game data.",
                    kGame.short_title, MB_ICONERROR);
        return false;
    }
    for (const Image& image : Images()) {
        if (!IsThisExe(image)) continue;
        const fs::path dll = CodeDll(image);
        std::error_code ec;
        if (!fs::is_regular_file(dll, ec) || ec || !BuiltUpdate(dll).empty()) {
            MessageBoxW(nullptr,
                        L"The prebuilt Hulk.dll is missing or does not match this base-game package. Re-extract the complete release.",
                        kGame.short_title, MB_ICONERROR);
            return false;
        }
        if (!dispatch::Load(dll)) {
            MessageBoxW(nullptr,
                        L"Hulk.dll could not be loaded. See the logs folder for the loader error.",
                        kGame.short_title, MB_ICONERROR);
            return false;
        }
        LOGR("Game code: loaded prebuilt %ls.dll; first-launch compilation is disabled.",
             image.exe.c_str());
        return true;
    }
    MessageBoxW(nullptr, L"This executable has no matching prebuilt game-code entry.",
                kGame.short_title, MB_ICONERROR);
    return false;
}"""

def patch_source(source: str) -> str:
    start_marker = "bool PrepareGameCode(const GameFiles& game) {"
    end_marker = "\n}\n\n}  // namespace app"
    if "#ifdef HULK_PREBUILT_GAME_CODE_ONLY\n" in source:
        if "#else\n" in source and "first-launch compilation is disabled" in source:
            return source
        raise ValueError("A partial or conflicting prebuilt-runtime patch already exists")
    start = source.find(start_marker)
    end = source.find(end_marker, start)
    if start < 0 or end < 0:
        raise ValueError("Pinned SDK PrepareGameCode anchor not found")
    original = source[start:end + 2]
    wrapped = (
        "#ifdef HULK_PREBUILT_GAME_CODE_ONLY\n"
        + PREBUILT_FUNCTION
        + "\n#else\n"
        + original
        + "\n#endif"
    )
    return source[:start] + wrapped + source[end + 2:]

def main() -> int:
    if len(sys.argv) != 2:
        print("usage: patch_sdk_prebuilt_runtime.py SDK_ROOT", file=sys.stderr)
        return 2
    source = Path(sys.argv[1]) / "runtime" / "app" / "game_code.cpp"
    if not source.is_file():
        print("pinned SDK runtime/app/game_code.cpp is missing", file=sys.stderr)
        return 2
    before = source.read_text(encoding="utf-8")
    after = patch_source(before)
    if after != before:
        source.write_text(after, encoding="utf-8", newline="\n")
    print("Hulk prebuilt DLL-only startup patch verified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
