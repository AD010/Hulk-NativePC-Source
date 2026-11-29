#!/usr/bin/env python3
"""Install the native XAudio2 output route against the pinned Windows SDK."""
from pathlib import Path
import sys

SYSTEM = "src/audio/sdl/sdl_audio_system.cpp"
BUILD = "src/audio/CMakeLists.txt"
HEADER = "include/rex/audio/hulk_xaudio2_output.h"
INCLUDE = "#include <rex/audio/wasapi/wasapi_exclusive_driver.h>\n"
INCLUDE_NEW = INCLUDE + """#include <rex/audio/hulk_xaudio2_output.h>
REXCVAR_DEFINE_BOOL(hulk_xaudio2_output, true, "Hulk/Audio",
                    "Native Windows XAudio2 output for the original mixed audio");
REXCVAR_DECLARE(bool, audio_keep_time);
"""
CREATE = "  auto driver = new SDLAudioDriver(memory_, semaphore);\n"
CREATE_NEW = """#if REX_PLATFORM_WIN32
  // Preserve explicit named-device, keep-time and exclusive preferences.
  // Default shared playback uses the Windows-native XAudio2 output.
  if (REXCVAR_GET(hulk_xaudio2_output) &&
      !REXCVAR_GET(audio_wasapi_exclusive) &&
      !REXCVAR_GET(audio_keep_time) && GetOutputDeviceName().empty()) {
    auto output = std::make_unique<hulk_output::XAudioOutput>(memory_, semaphore);
    if (output->Initialize()) {
      *out_driver = output.release();
      return X_STATUS_SUCCESS;
    }
    REXAPU_WARN("[HULK/XAUDIO2-OUTPUT] initialization failed; using original shared output");
  }
#endif
""" + CREATE
DESTROY = "  auto sdldriver = dynamic_cast<SDLAudioDriver*>(driver);\n"
DESTROY_NEW = """#if REX_PLATFORM_WIN32
  if (auto native = dynamic_cast<hulk_output::XAudioOutput*>(driver)) {
    delete native;
    return;
  }
#endif
""" + DESTROY
LINK = "    target_link_libraries(rexaudio PRIVATE ole32)\n"
LINK_NEW = "    target_link_libraries(rexaudio PRIVATE ole32 xaudio2)\n"

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Pinned audio source anchor changed: " + old)
    return text.replace(old,new,1)

def patch_system(text):
    if all(text.count(anchor)==1 for anchor in (INCLUDE_NEW,CREATE_NEW,DESTROY_NEW)):
        return text
    if "hulk_xaudio2_output" in text:
        raise ValueError("Partial XAudio2 audio patch")
    return replace_once(replace_once(replace_once(text,INCLUDE,INCLUDE_NEW),
                                    CREATE,CREATE_NEW),DESTROY,DESTROY_NEW)

def patch_build(text):
    if text.count(LINK_NEW)==1:
        return text
    return replace_once(text,LINK,LINK_NEW)

def main():
    if len(sys.argv)!=2: raise SystemExit("Usage: patch_sdk_hulk_xaudio2_output.py SDK_ROOT")
    root=Path(sys.argv[1])
    system=root/SYSTEM
    build=root/BUILD
    updated=patch_system(system.read_text(encoding="utf-8"))
    linked=patch_build(build.read_text(encoding="utf-8"))
    assert patch_system(updated)==updated and patch_build(linked)==linked
    header=(Path(__file__).resolve().parents[1]/"native_port/src/hulk_xaudio2_output.h").read_text(encoding="utf-8")
    target=root/HEADER
    target.parent.mkdir(parents=True,exist_ok=True)
    target.write_text(header,encoding="utf-8",newline="\n")
    system.write_text(updated,encoding="utf-8",newline="\n")
    build.write_text(linked,encoding="utf-8",newline="\n")
    print("Hulk native Windows XAudio2 output installed")
if __name__=="__main__": main()
