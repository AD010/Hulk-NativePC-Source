#!/usr/bin/env python3
"""Build the existing provider-free guest sync processor as an optional static library.

Run after patch_sdk_native_only.py. Preserve the reviewed CPU ring/IRQ/fence
implementation, without linking the legacy Vulkan renderer or SPIR-V translator.
The PPC/OS runtime remains a separate dependency; this does not replace it.
"""
from pathlib import Path
import sys

# Exact source inventory for the experimental CPU synchronization build.
# Keep register, packet execution, timing, and live shader identity; never
# compile rasterization caches, primitive conversion or shader translators
# into this target. The original SDK's regular plugin is unchanged.
SYNC_SOURCES = (
    "flags.cpp",
    "register_file.cpp",
    "registers.cpp",
    "pipeline/shader/shader.cpp",
    "format/ucode.cpp",
    "sampler_info.cpp",
    "graphics_system.cpp",
    "command_processor.cpp",
    "hulk_guest_sync.cpp",
)


def replace_once(source, before, after):
    if source.count(after) == 1:
        return source
    if source.count(before) != 1 or after in source:
        raise ValueError('Unexpected pinned SDK anchor: ' + before[:80])
    return source.replace(before, after, 1)


def patch(sdk):
    root = Path(sdk) / 'src' / 'graphics'
    cmake = root / 'CMakeLists.txt'
    src = (root / 'vulkan' / 'graphics_system.cpp').read_text(encoding='utf-8')
    start = 'namespace {\n// This processor uses the SDK\'s existing ring, register, interrupt, gamma'
    end = '\n} // namespace\n\nstd::unique_ptr<CommandProcessor> VulkanGraphicsSystem::CreateCommandProcessor()'
    if src.count(start) != 1 or src.count(end) != 1:
        raise ValueError('Provider-free SDK sync processor is not the reviewed implementation')
    begin = src.index(start)
    stop = src.index(end, begin)
    processor = src[begin:stop] + '\n} // namespace\n'
    if 'class HulkSyncCommandProcessor final : public CommandProcessor' not in processor:
        raise ValueError('Missing original provider-free sync processor')
    license_header = src[:src.index('#include')]
    sync = license_header + '''// Generated from the reviewed provider-free Hulk SDK patch.
#include <algorithm>
#include <bit>
#include <map>
#include <rex/hash.h>
#include <rex/math.h>
#include <rex/logging.h>
#include <rex/graphics/pipeline/shader/shader.h>
#include <rex/graphics/command_processor.h>
#include <rex/graphics/graphics_system.h>
#include <rex/system/kernel_state.h>
namespace rex::graphics {
''' + processor + '''
class HulkEmbeddedGraphicsSystem final : public GraphicsSystem {
 public:
  // The existing provider-free base setup recognizes this backend tag.
  // No Vulkan provider, shader translator or VkDevice is constructed here.
  std::string name() const override { return "Vulkan"; }
 protected:
  void CreateProvider(bool) override {}
  std::unique_ptr<CommandProcessor> CreateCommandProcessor() override {
    REXGPU_INFO("Hulk EoR: statically embedded guest synchronization");
    return std::make_unique<HulkSyncCommandProcessor>(this, kernel_state_);
  }
};
} // namespace rex::graphics
extern "C" rex::system::IGraphicsSystem* hulk_create_embedded_guest_sync() {
  return new rex::graphics::HulkEmbeddedGraphicsSystem();
}
'''
    s = cmake.read_text(encoding='utf-8')
    sync_source_block = "    set(REXGPU_XENOS_SOURCES\n" + "".join(
        "        " + name + "\n" for name in SYNC_SOURCES) + "    )"
    changes = (
        ('set(REXGPU_XENOS_SOURCES\n', '''option(HULK_EOR_EMBEDDED_GUEST_SYNC "Embed provider-free guest sync in the game EXE" OFF)
if(HULK_EOR_EMBEDDED_GUEST_SYNC AND (NOT WIN32 OR NOT REXGLUE_USE_VULKAN OR REXGLUE_USE_D3D12))
    message(FATAL_ERROR "Embedded Hulk guest sync requires the pinned Windows EoR build")
endif()
set(REXGPU_XENOS_SOURCES
'''),
        ('if(REXGLUE_USE_VULKAN)\n    list(APPEND REXGPU_XENOS_SOURCES ${REXGPU_XENOS_SPIRV_SOURCES} ${REXGPU_XENOS_VULKAN_SOURCES})\nendif()', '''if(HULK_EOR_EMBEDDED_GUEST_SYNC)
''' + sync_source_block + '''
elseif(REXGLUE_USE_VULKAN)
    list(APPEND REXGPU_XENOS_SOURCES ${REXGPU_XENOS_SPIRV_SOURCES} ${REXGPU_XENOS_VULKAN_SOURCES})
endif()'''),
        ('add_library(rexgpu-xenos SHARED ${REXGPU_XENOS_SOURCES})', '''if(HULK_EOR_EMBEDDED_GUEST_SYNC)
    add_library(rexgpu-xenos STATIC ${REXGPU_XENOS_SOURCES})
    set_target_properties(rexgpu-xenos PROPERTIES OUTPUT_NAME hulk_guest_sync)
else()
    add_library(rexgpu-xenos SHARED ${REXGPU_XENOS_SOURCES})
endif()'''),
        ('rexglue_add_version_resource(rexgpu-xenos DESCRIPTION "ReXGlue Xenos GPU emulation")', '''if(NOT HULK_EOR_EMBEDDED_GUEST_SYNC)
    rexglue_add_version_resource(rexgpu-xenos DESCRIPTION "ReXGlue Xenos GPU emulation")
endif()'''),
        ('if(REXGLUE_USE_VULKAN)\n    target_link_libraries(rexgpu-xenos PRIVATE', '''if(REXGLUE_USE_VULKAN AND NOT HULK_EOR_EMBEDDED_GUEST_SYNC)
    target_link_libraries(rexgpu-xenos PRIVATE'''),
    )
    for before, after in changes:
        s = replace_once(s, before, after)
    # The static target uses an explicit allowlist, not the SDK's broad
    # common graphics inventory. The separate EoR renderer owns all drawing.
    (root / 'hulk_guest_sync.cpp').write_text(sync, encoding='utf-8', newline='\n')
    cmake.write_text(s, encoding='utf-8', newline='\n')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: patch_sdk_hulk_embedded_sync.py SDK_ROOT')
    patch(sys.argv[1])
