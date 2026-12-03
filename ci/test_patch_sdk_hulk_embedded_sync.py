import tempfile
import unittest
from pathlib import Path
from patch_sdk_hulk_embedded_sync import patch, SYNC_SOURCES

CMAKE = '''set(REXGPU_XENOS_SOURCES
    plugin_main.cpp
    command_processor.cpp
)
if(REXGLUE_USE_VULKAN)
    list(APPEND REXGPU_XENOS_SOURCES ${REXGPU_XENOS_SPIRV_SOURCES} ${REXGPU_XENOS_VULKAN_SOURCES})
endif()
add_library(rexgpu-xenos SHARED ${REXGPU_XENOS_SOURCES})
rexglue_add_version_resource(rexgpu-xenos DESCRIPTION "ReXGlue Xenos GPU emulation")
if(REXGLUE_USE_VULKAN)
    target_link_libraries(rexgpu-xenos PRIVATE glslang)
endif()
'''
CPP = '''// SDK license
#include <rex/graphics/vulkan/graphics_system.h>
namespace rex::graphics::vulkan {
namespace {
// This processor uses the SDK's existing ring, register, interrupt, gamma
class HulkSyncCommandProcessor final : public CommandProcessor {};
} // namespace

std::unique_ptr<CommandProcessor> VulkanGraphicsSystem::CreateCommandProcessor() {
  return {};
}
}
'''


class EmbeddedSyncTests(unittest.TestCase):
    def setup_sdk(self, tmp, cmake=CMAKE, cpp=CPP):
        root = Path(tmp) / 'src/graphics'
        (root / 'vulkan').mkdir(parents=True)
        (root / 'vulkan/graphics_system.cpp').write_text(cpp, encoding='utf-8')
        (root / 'CMakeLists.txt').write_text(cmake, encoding='utf-8')
        return root

    def test_static_source_selection_and_idempotence(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = self.setup_sdk(tmp)
            patch(tmp)
            cmake = (root / 'CMakeLists.txt').read_text()
            cpp = (root / 'hulk_guest_sync.cpp').read_text()
            embedded = cmake.split('if(HULK_EOR_EMBEDDED_GUEST_SYNC)\n', 1)[1].split(
                'elseif(REXGLUE_USE_VULKAN)', 1)[0]
            actual = embedded.split('set(REXGPU_XENOS_SOURCES\n', 1)[1].split(')', 1)[0].split()
            self.assertEqual(tuple(actual), SYNC_SOURCES)
            self.assertNotIn('plugin_main.cpp', actual)
            self.assertNotIn('pipeline/shader/translator.cpp', actual)
            self.assertIn('add_library(rexgpu-xenos STATIC', cmake)
            self.assertIn('elseif(REXGLUE_USE_VULKAN)', cmake)
            self.assertIn('if(REXGLUE_USE_VULKAN AND NOT HULK_EOR_EMBEDDED_GUEST_SYNC)', cmake)
            self.assertIn('HulkSyncCommandProcessor final : public CommandProcessor', cpp)
            self.assertIn('hulk_create_embedded_guest_sync()', cpp)
            self.assertNotIn('VulkanCommandProcessor', cpp)
            self.assertNotIn('rex/graphics/vulkan/', cpp)
            patch(tmp)
            self.assertEqual(cmake, (root / 'CMakeLists.txt').read_text())
            self.assertEqual(cpp, (root / 'hulk_guest_sync.cpp').read_text())

    def test_changed_sdk_cmake_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            changed = CMAKE.replace('add_library(rexgpu-xenos SHARED', 'add_library(rexgpu-xenos MODULE')
            root = self.setup_sdk(tmp, cmake=changed)
            with self.assertRaises(ValueError):
                patch(tmp)
            self.assertEqual(changed, (root / 'CMakeLists.txt').read_text())
            self.assertFalse((root / 'hulk_guest_sync.cpp').exists())

    def test_missing_sync_processor_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = self.setup_sdk(tmp, cpp=CPP.replace('class HulkSyncCommandProcessor', 'class OtherProcessor'))
            with self.assertRaises(ValueError):
                patch(tmp)
            self.assertEqual(CMAKE, (root / 'CMakeLists.txt').read_text())


if __name__ == '__main__':
    unittest.main()
