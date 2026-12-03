import unittest
from audit_hulk_embedded_sync_graph import audit, REQUIRED


def entry(path, target="rexgpu-xenos"):
    return {"file": "C:/sdk/src/graphics/" + path,
            "command": "clang++ -o src/graphics/CMakeFiles/" + target + ".dir/" + path + ".obj"}


class EmbeddedGraphTests(unittest.TestCase):
    def test_sync_graph(self):
        found, missing, bad = audit([entry(p) for p in REQUIRED], "C:/sdk")
        self.assertEqual(found, REQUIRED)
        self.assertFalse(missing or bad)

    def test_backend_sources_rejected(self):
        banned = {"plugin_main.cpp", "vulkan/command_processor.cpp", "d3d12/shader.cpp",
                  "pipeline/shader/spirv_translator.cpp", "pipeline/shader/dxbc.cpp",
                  "pipeline/shader/translator.cpp", "pipeline/shader/interpreter.cpp",
                  "pipeline/render_target/cache.cpp", "pipeline/texture/cache.cpp",
                  "primitive_processor.cpp", "shared_memory.cpp", "util/draw.cpp",
                  "packet_disassembler.cpp", "unreviewed_new_source.cpp"}
        _, missing, bad = audit([entry(p) for p in REQUIRED | banned], "C:/sdk")
        self.assertFalse(missing)
        self.assertEqual(bad, banned)

    def test_wrong_target_not_counted(self):
        _, missing, bad = audit([entry(p, "rexruntime") for p in REQUIRED], "C:/sdk")
        self.assertEqual(missing, REQUIRED)
        self.assertFalse(bad)

    def test_windows_output_field(self):
        entries = [{"file": ("C:/sdk/src/graphics/" + p).replace("/", "\\"),
                    "output": ("src/graphics/CMakeFiles/rexgpu-xenos.dir/" + p + ".obj").replace("/", "\\")}
                   for p in REQUIRED]
        _, missing, bad = audit(entries, "C:\\sdk")
        self.assertFalse(missing or bad)


if __name__ == "__main__":
    unittest.main()
