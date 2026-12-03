#!/usr/bin/env python3
"""Install the native XAudio2 output route against the pinned Windows SDK."""
from pathlib import Path
import sys

SYSTEM = "src/audio/sdl/sdl_audio_system.cpp"
BUILD = "src/audio/CMakeLists.txt"
XMA = "src/kernel/xboxkrnl/xboxkrnl_audio_xma.cpp"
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

# Upstream ReXGlue PR #707: the title supplies a 12-byte big-endian
# loop request, not the 64-byte hardware context. The pinned SDK already
# has the correct request struct and all five field assignments.
XMA_LOOP_LAYOUT = "struct XMA_LOOP_DATA {\n  rex::be<uint32_t> loop_start;\n  rex::be<uint32_t> loop_end;\n  uint8_t loop_count;\n  uint8_t loop_subframe_end;\n  uint8_t loop_subframe_skip;\n};\nstatic_assert_size(XMA_LOOP_DATA, 12);"
XMA_LOOP_OLD = "u32 XMASetLoopData_entry(mapped_void context_ptr, ppc_ptr_t<XMA_CONTEXT_DATA> loop_data) {\n  XMA_CONTEXT_DATA context(context_ptr);\n\n  context.loop_start = loop_data->loop_start;\n  context.loop_end = loop_data->loop_end;\n  context.loop_count = loop_data->loop_count;\n  context.loop_subframe_end = loop_data->loop_subframe_end;\n  context.loop_subframe_skip = loop_data->loop_subframe_skip;\n\n  context.Store(context_ptr);\n\n  return 0;\n}"
XMA_LOOP_NEW = "u32 XMASetLoopData_entry(mapped_void context_ptr, ppc_ptr_t<XMA_LOOP_DATA> loop_data) {\n  XMA_CONTEXT_DATA context(context_ptr);\n\n  context.loop_start = loop_data->loop_start;\n  context.loop_end = loop_data->loop_end;\n  context.loop_count = loop_data->loop_count;\n  context.loop_subframe_end = loop_data->loop_subframe_end;\n  context.loop_subframe_skip = loop_data->loop_subframe_skip;\n\n  context.Store(context_ptr);\n\n  return 0;\n}"

def patch_xma_loop(text):
    if text.count(XMA_LOOP_LAYOUT) != 1:
        raise ValueError("Pinned XMA loop request layout changed")
    if text.count(XMA_LOOP_NEW) == 1 and XMA_LOOP_OLD not in text:
        return text
    if text.count(XMA_LOOP_OLD) != 1 or XMA_LOOP_NEW in text:
        raise ValueError("Pinned XMA loop setter changed")
    return text.replace(XMA_LOOP_OLD, XMA_LOOP_NEW, 1)

def main():
    if len(sys.argv)!=2: raise SystemExit("Usage: patch_sdk_hulk_xaudio2_output.py SDK_ROOT")
    root=Path(sys.argv[1])
    system=root/SYSTEM
    build=root/BUILD
    xma=root/XMA
    loop_source=xma.read_text(encoding="utf-8")
    loop_fixed=patch_xma_loop(loop_source)
    updated=patch_system(system.read_text(encoding="utf-8"))
    linked=patch_build(build.read_text(encoding="utf-8"))
    assert patch_system(updated)==updated and patch_build(linked)==linked
    header=(Path(__file__).resolve().parents[1]/"native_port/src/hulk_xaudio2_output.h").read_text(encoding="utf-8")
    target=root/HEADER
    target.parent.mkdir(parents=True,exist_ok=True)
    target.write_text(header,encoding="utf-8",newline="\n")
    system.write_text(updated,encoding="utf-8",newline="\n")
    build.write_text(linked,encoding="utf-8",newline="\n")
    if loop_fixed != loop_source:
        xma.write_text(loop_fixed,encoding="utf-8",newline="\n")
    print("Hulk native Windows XAudio2 output installed")
if __name__=="__main__": main()
