#!/usr/bin/env python3
"""NativePC host/resource/renderer source-contract regressions.

These assertions are independent of the retired ReXGlue/PPC application builder.
They protect the native host graph, original USA archive-source integration,
optional HPK cache support, PC audio ownership, and rendering contracts.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NativePcSourceContractTests(unittest.TestCase):
    def test_nativepc_package_graph_excludes_xdk_capture_and_xenos_decoders(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        start = cmake.index("function(hulk_add_eor_native_pc_resources_target)")
        end = cmake.index("endfunction()", start)
        pc_resources = cmake[start:end]
        for source in (
            "src/eor_model_resource.cpp",
            "src/eor_model_surfaces.cpp",
            "src/eor_native_mesh_geometry.cpp",
            "src/eor_native_attributes.cpp",
            "src/eor_native_mesh_upload.cpp",
            "src/eor_original_model_upload.cpp",
            "src/eor_native_world_stream.cpp",
            "src/eor_native_pc_package.cpp",
            "src/eor_native_pc_texture_package.cpp",
        ):
            self.assertIn(source, pc_resources)
        for legacy_source in (
            "eor_xdk_draw_capture.cpp",
            "eor_xenos_texture_mips.cpp",
            "eor_aot_draw_bridge.cpp",
            "eor_source_mip_resolver.cpp",
        ):
            self.assertNotIn(legacy_source, pc_resources)

        gpu_start = cmake.index("function(hulk_add_eor_native_pc_gpu_target)")
        gpu_end = cmake.index("endfunction()", gpu_start)
        pc_gpu = cmake[gpu_start:gpu_end]
        self.assertIn("hulk_eor_native_pc_resources", pc_gpu)
        self.assertNotIn("hulk_eor_native_resources", pc_gpu)

        legacy_start = cmake.index("function(hulk_add_eor_native_resources_target)")
        legacy_end = cmake.index("endfunction()", legacy_start)
        legacy = cmake[legacy_start:legacy_end]
        self.assertIn("hulk_add_eor_native_pc_resources_target()", legacy)
        self.assertIn("hulk_eor_native_pc_resources", legacy)

    def test_nativepc_texture_package_bgra_fixture_declares_linear_pitch(self):
        texture_test = (
            ROOT / "ci/eor_native_pc_texture_package_test.cpp"
        ).read_text(encoding="utf-8")
        dds = texture_test.split("std::vector<std::byte> Dds()", 1)[1].split("return b;", 1)[0]
        self.assertIn("Patch32(b,8,0x100f)", dds)

    def test_nativepc_texture_package_r8_fixture_declares_one_mip(self):
        texture_test = (
            ROOT / "ci/eor_native_pc_texture_package_test.cpp"
        ).read_text(encoding="utf-8")
        r8 = texture_test.split("const auto r8=DecodeNativePcDds", 1)[1].split("return b;", 1)[0]
        self.assertIn("set(28,1)", r8)

    def test_nativepc_model_export_releases_source_bytes_and_accounts_non_geometry(self):
        exporter = (ROOT / "ci/eor_export_native_models.cpp").read_text(encoding="utf-8")
        self.assertIn("native->model.bytes.clear();", exporter)
        self.assertIn("native->model.bytes.shrink_to_fit();", exporter)
        self.assertIn("native->decoded_meshes.empty()", exporter)
        self.assertIn("no_indexed_geometry", exporter)
        self.assertIn("WritePackage(temporary,geometry_hashes", exporter)
        self.assertNotIn("WritePackage(temporary,hashes", exporter)

    def test_nativepc_texture_package_test_imports_the_shared_crc_namespace(self):
        texture_test = (
            ROOT / "ci/eor_native_pc_texture_package_test.cpp"
        ).read_text(encoding="utf-8")
        self.assertIn("using hulk::eor::BufferCrc32;", texture_test)

    def test_nativepc_offline_export_does_not_build_the_legacy_renderer(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        conversion_start = cmake.index(
            "function(hulk_add_eor_native_asset_conversion_target)"
        )
        conversion_end = cmake.index("endfunction()", conversion_start)
        conversion = cmake[conversion_start:conversion_end]
        for source in (
            "src/eor_archive.cpp",
            "src/eor_usa_index.cpp",
            "src/eor_original_model_assets.cpp",
            "src/eor_original_texture_assets.cpp",
            "src/eor_original_texture_archive_streams.cpp",
            "src/eor_original_texture_streams.cpp",
            "src/eor_original_texture_mip_ranges.cpp",
            "src/eor_original_texture_gpu_layout.cpp",
            "src/eor_xenos_texture_mips.cpp",
        ):
            self.assertIn(source, conversion)
        for renderer_source in (
            "eor_xdk_draw_capture.cpp",
            "eor_aot_draw_bridge.cpp",
            "eor_spirv_bank.cpp",
            "eor_native_frame.cpp",
            "eor_original_model_upload.cpp",
        ):
            self.assertNotIn(renderer_source, conversion)

        export_start = cmake.index("if(HULK_NATIVE_RESOURCE_EXPORT_ONLY)")
        export_end = cmake.index("option(HULK_NATIVE_CORE_ONLY", export_start)
        export_mode = cmake[export_start:export_end]
        self.assertIn("hulk_add_eor_native_asset_conversion_target()", export_mode)
        self.assertNotIn("hulk_add_eor_native_resources_target()", export_mode)
        self.assertNotIn("hulk_add_original_archive_compat()", export_mode)
        self.assertIn("hulk_eor_native_asset_conversion", export_mode)
        self.assertIn("hulk_eor_native_pc_resources", export_mode)

    def test_diligent_subtree_is_created_without_sccache_launcher(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        policy = cmake.split(
            "function(hulk_configure_diligent_cpu_isa)", 1
        )[1].split("endfunction()", 1)[0]
        self.assertIn("get_target_property(_hulk_accessories_launcher", policy)
        self.assertIn("compiler launcher disabled", policy)
        self.assertIn("foreach(_target IN ITEMS", policy)
        for target in (
            "Diligent-GraphicsAccessories",
            "Diligent-Common",
            "Diligent-GraphicsEngineVk-static",
            "SPIRV-Tools-static",
            "SPIRV-Tools-opt",
            "spirv-cross-core",
            "spirv-cross-glsl",
            "Diligent-ShaderTools",
        ):
            self.assertIn(target, policy)
        self.assertIn("foreach(_language IN ITEMS C CXX)", policy)
        self.assertNotIn("set_property(TARGET Diligent-GraphicsAccessories", policy)
        standalone = cmake.split("if(HULK_NATIVE_EOR_VULKAN_ONLY)", 1)[1].split(
            "if(HULK_NATIVE_CORE_ONLY)", 1
        )[0]
        add = standalone.index('add_subdirectory("${_hulk_diligent_source}"')
        clear_c = standalone.rfind('set(CMAKE_C_COMPILER_LAUNCHER "")', 0, add)
        clear_cxx = standalone.rfind('set(CMAKE_CXX_COMPILER_LAUNCHER "")', 0, add)
        restore_c = standalone.index(
            'set(CMAKE_C_COMPILER_LAUNCHER "${_hulk_parent_c_launcher}")', add
        )
        restore_cxx = standalone.index(
            'set(CMAKE_CXX_COMPILER_LAUNCHER "${_hulk_parent_cxx_launcher}")', add
        )
        self.assertGreater(clear_c, 0)
        self.assertGreater(clear_cxx, clear_c)
        self.assertGreater(restore_c, add)
        self.assertGreater(restore_cxx, add)
        self.assertLess(add, restore_c)
        self.assertLess(add, restore_cxx)
        self.assertIn('set(CMAKE_CXX_COMPILER_LAUNCHER "" CACHE STRING "DiligentCore direct compiler" FORCE)', standalone)
        self.assertIn('set(CMAKE_CXX_COMPILER_LAUNCHER "${_hulk_parent_cxx_launcher}" CACHE STRING "NativePC compiler launcher" FORCE)', standalone)
        self.assertIn("hulk_disable_compiler_launchers_in_subtree(", standalone)

    def test_renderer_window_registration_has_matching_rollback(self):
        window = (ROOT / "native_port/src/launcher/game_window.cpp").read_text(encoding="utf-8")
        startup = (ROOT / "native_port/src/eor_win32_startup.cpp").read_text(encoding="utf-8")
        self.assertIn("void GameWindowUnregisterNativeWindow(void* handle) noexcept", window)
        self.assertIn("compare_exchange_strong(expected,nullptr", window)
        self.assertIn("std::function<void(void*)> unregister_window", (ROOT / "native_port/src/eor_native_startup.h").read_text())
        self.assertIn("services.unregister_window(hwnd)", startup)
        self.assertIn("GameWindowUnregisterNativeWindow(handle)", (ROOT / "native_port/src/main.cpp").read_text())

    def test_native_host_exception_handling_is_limited_to_required_translation_units(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        native_core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        self.assertNotIn("src/eor_guest_memory.cpp", native_core)
        self.assertNotIn("src/eor_xex_runtime_mode.cpp", native_core)
        adapter = cmake.split("add_library(hulk_xex_compat_core STATIC", 1)[1].split(")", 1)[0]
        self.assertIn("src/eor_guest_memory.cpp", adapter)
        self.assertIn("src/eor_xex_runtime_mode.cpp", adapter)
        self.assertIn("src/native_game_data_root_store.cpp", native_core)
        for console_audio_source in (
            "src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
            "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma.cpp",
            "src/eor_fsb3_xma_stub.cpp"):
            self.assertNotIn(console_audio_source, native_core)
        self.assertIn("src/assets_locator.cpp", native_core)
        self.assertIn("function(hulk_enable_native_host_exceptions target)", cmake)
        for target in (
            "hulk_native_core",
            "hulk_eor_native_resources",
            "hulk_eor_native_gpu",
            "hulk_eor_win32_vulkan_host",
        ):
            self.assertIn(f"hulk_enable_native_host_exceptions({target})", cmake)
        self.assertIn("target_compile_options(${target} PRIVATE /EHsc)", cmake)
        self.assertIn("target_compile_options(${target} PRIVATE -fexceptions)", cmake)
        self.assertNotIn("hulk_enable_native_host_exceptions(incredible_hulk)", cmake)
        self.assertIn("src/eor_native_pcm_audio_xaudio2.cpp", cmake)
        self.assertIn("target_link_libraries(hulk_native_core PUBLIC shell32 ole32 comdlg32 bcrypt xaudio2)", cmake)
        pcm_header = (ROOT / "native_port/src/eor_native_pcm_audio_xaudio2.h").read_text(encoding="utf-8")
        pcm_source = (ROOT / "native_port/src/eor_native_pcm_audio_xaudio2.cpp").read_text(encoding="utf-8")
        self.assertIn("ValidNativePcm16", pcm_header)
        self.assertIn("NativePcmXAudio2Output", pcm_header)
        for forbidden in ("eor_fmod_project.h", "eor_fsb3", "eor_archive.h", "rex/"):
            self.assertNotIn(forbidden, pcm_header + pcm_source)
        test_source = (ROOT / "ci/eor_native_audio_pcm_test.cpp").read_text(encoding="utf-8")
        self.assertIn("eor_native_pcm_audio_xaudio2.h", test_source)
        self.assertNotIn("eor_native_audio_xaudio2.h", test_source)
        self.assertNotIn("eor_native_audio_route.h", test_source)

    def test_native_pc_game_data_catalog_is_optional_preconverted_cache(self):
        header = (ROOT / "native_port/src/eor_native_pc_game_data.h").read_text(encoding="utf-8")
        source = (ROOT / "native_port/src/eor_native_pc_game_data.cpp").read_text(encoding="utf-8")
        for text in (header, source):
            self.assertNotIn("eor_archive.h", text)
            self.assertNotIn("OriginalXboxTextureAssets", text)
            self.assertNotIn("OriginalModelAssets", text)
        self.assertIn("Optional preconverted host-cache catalog", header)
        self.assertIn("NOT the canonical installed asset format", header)
        self.assertIn('root_/"models.hpk"', source)
        self.assertIn("textures::OpenNativePcTextureSource(root_)", source)
        texture_package = (
            ROOT / "native_port/src/eor_native_pc_texture_package.cpp"
        ).read_text(encoding="utf-8")
        self.assertIn('install_root/"textures.hpk"', texture_package)
        self.assertIn("TakeModelSource()", header)
        self.assertIn("CreateWorldStream(", header)
        self.assertIn("std::make_unique<NativeWorldStream>", source)
        self.assertIn("InitializeTextureResidency", header)
        self.assertIn("DiligentNativePcTextureResidency", header)

    def test_original_ind_arc_is_the_default_native_game_data_provider(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        gpu = cmake.split("function(hulk_add_eor_native_gpu_target)", 1)[1].split("endfunction()", 1)[0]
        for required in (
            "hulk_add_eor_native_resources_target()",
            "hulk_add_original_archive_compat()",
            "src/eor_diligent_xenos_textures.cpp",
            "src/eor_diligent_original_texture_residency.cpp",
            "src/eor_native_archive_game_data.cpp",
            "hulk_original_archive_compat",
        ):
            self.assertIn(required, gpu)
        for forbidden in (
            "hulk_eor_native_pc_gpu",
            "hulk_add_eor_native_pc_gpu_target()",
            "eor_diligent_pc_eor_residency.cpp",
            "models.hpk",
            "textures.hpk",
        ):
            self.assertNotIn(forbidden, gpu)
        self.assertNotIn(
            "target_link_libraries(incredible_hulk PRIVATE hulk_eor_native_pc_gpu)",
            cmake,
        )

        catalog_header = (ROOT / "native_port/src/eor_native_archive_game_data.h").read_text(encoding="utf-8")
        catalog = (ROOT / "native_port/src/eor_native_archive_game_data.cpp").read_text(encoding="utf-8")
        self.assertIn("class NativeOriginalArcGameDataCatalog final", catalog_header)
        for token in (
            "source::FindGraphicsArchives(root_)",
            "Index::LoadPinnedUsaGraphicsArchive(found->index)",
            "models->second.size()!=4174u",
            "texture_group->second.size()!=6669u",
            "streams->second.size()!=5836u",
            "ArchiveCoversIndexedGroup(models->second,found->models)",
            "ArchiveCoversIndexedGroup(texture_group->second,found->textures)",
            "ArchiveCoversIndexedGroup(streams->second,found->streams)",
            "OriginalXboxTextureAssets::OpenPinnedUsa",
            "std::make_unique<ArchiveModelSource>",
            "std::make_unique<gpu::DiligentOriginalTextureResidency>",
        ):
            self.assertIn(token, catalog)

        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        for token in (
            "source::GraphicsArchivePaths original_archives",
            "textures::OriginalXboxTextureAssets original_texture_assets",
            "gpu::DiligentOriginalTextureResidency textures",
            "OriginalXboxTextureAssets::OpenPinnedUsa",
            "candidates->LoadFromOriginalXboxArchive",
            "std::make_unique<world::ArchiveModelSource>",
        ):
            self.assertIn(token, bridge)
        owner = bridge.split("struct AutomaticEorOwner {", 1)[1].split(
            "AutomaticEorOwner(", 1
        )[0]
        self.assertIn("gpu::DiligentOriginalTextureResidency& textures;", owner)
        for forbidden in (
            "NativePcPackageModelSource",
            "NativePcTexturePackage",
            "DiligentNativePcEorTextureResidency",
            "models.hpk",
            "textures.hpk",
            "InstallNativePcPackageRoot",
            "g_native_pc_package_root",
        ):
            self.assertNotIn(forbidden, bridge)

        startup = (ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        self.assertNotIn("InstallNativePcPackageRoot", startup)
        self.assertNotIn("models.hpk", startup)
        self.assertNotIn("textures.hpk", startup)
        self.assertIn("FindGraphicsArchives", startup)

    def test_native_pc_gpu_target_excludes_xbox_texture_runtime(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        target = cmake.split("function(hulk_add_eor_native_pc_gpu_target)", 1)[1].split("endfunction()", 1)[0]
        for forbidden in ("eor_diligent_xenos_textures.cpp", "eor_diligent_material_textures.cpp",
                          "eor_diligent_texture_residency.cpp", "hulk_eor_native_gpu",
                          "hulk_original_archive_compat", "eor_diligent_texture.cpp"):
            self.assertNotIn(forbidden, target)
        for required in ("eor_diligent_pc_texture.cpp", "eor_diligent_pc_dds_upload.cpp",
                         "eor_diligent_pc_texture_residency.cpp", "eor_native_pc_game_data.cpp"):
            self.assertIn(required, target)
        for path in ("eor_diligent_pc_texture.h", "eor_diligent_pc_dds_upload.h",
                     "eor_diligent_pc_texture_residency.h", "eor_native_pc_game_data.h"):
            source = (ROOT / "native_port/src" / path).read_text(encoding="utf-8")
            self.assertNotIn("guest_object", source)
            source_without_comments = re.sub(r"//[^\n]*|/\*[\s\S]*?\*/", "", source)
            # Original XDK sampler declarations are inert shader-reflection
            # metadata, not a runtime import or texture backend. Reject the
            # actual guest/XDK runtime namespaces and adapter spellings.
            lowered = source_without_comments.lower()
            for forbidden in ("xdk::", "xboxkrnl", "xam::", "xenos"):
                self.assertNotIn(forbidden, lowered)
            self.assertNotIn("eor_diligent_texture.h", source)

    def test_native_pc_texture_package_is_archive_free_and_complete(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        reader = (ROOT / "native_port/src/eor_native_pc_texture_package.cpp").read_text(encoding="utf-8")
        header = (ROOT / "native_port/src/eor_native_pc_texture_package.h").read_text(encoding="utf-8")
        exporter = (ROOT / "ci/eor_export_native_textures.cpp").read_text(encoding="utf-8")
        dds = (ROOT / "native_port/src/eor_native_dds_export.h").read_text(encoding="utf-8")
        self.assertIn("src/eor_native_pc_texture_package.cpp", cmake)
        self.assertIn("class NativePcTexturePackage final", header)
        self.assertIn("BufferCrc32(directory)", reader)
        self.assertIn("BufferCrc32(payload)", reader)
        self.assertNotIn("ReadResource(", reader)
        self.assertNotIn("Index::Load", reader)
        self.assertIn('"HULKTPK1"', exporter)
        self.assertIn("No incomplete textures.hpk retained", exporter)
        self.assertIn("eor_native_pc_texture_package_test", cmake)
        self.assertNotIn("expand==1", dds)
        self.assertIn("Native PC DDS base pitch/linear size mismatch", reader)
        self.assertIn("DecodeNativePcDds(image.hash,bytes)", exporter)
        self.assertIn("layout.block==4u", reader)

    def test_native_pc_model_package_is_a_host_only_runtime_source(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        resources = cmake.split("function(hulk_add_eor_native_pc_resources_target)", 1)[1].split("endfunction()", 1)[0]
        package = (ROOT / "native_port/src/eor_native_pc_package.cpp").read_text(encoding="utf-8")
        package_header = (ROOT / "native_port/src/eor_native_pc_package.h").read_text(encoding="utf-8")
        uploader = (ROOT / "native_port/src/eor_native_mesh_upload.cpp").read_text(encoding="utf-8")
        converter = (ROOT / "ci/eor_export_native_models.cpp").read_text(encoding="utf-8")
        self.assertIn("src/eor_native_pc_package.cpp", resources)
        self.assertIn("class NativePcPackageModelSource final : public ModelSource", package_header)
        self.assertIn("BufferCrc32(directory)", package)
        self.assertIn("BufferCrc32(payload)", package)
        self.assertNotIn("ReadResource(", package)
        self.assertNotIn("Index::Load", package)
        for path in ("eor_native_model_types.h", "eor_original_model_upload.h",
                     "eor_native_world_stream.h", "eor_native_pc_package.h",
                     "eor_diligent_texture.h", "eor_diligent_pc_dds_upload.h",
                     "eor_diligent_pc_texture_residency.h"):
            self.assertNotIn("eor_archive.h", (ROOT / "native_port/src" / path).read_text(encoding="utf-8"))
        self.assertNotIn("eor_original_texture_assets.h",
                         (ROOT / "native_port/src/eor_diligent_pc_texture_residency.h").read_text(encoding="utf-8"))
        self.assertIn("native_pc_package_payload", uploader)
        self.assertIn("DecodeOriginalXboxArchiveAttribute", converter)
        self.assertIn("original_vertex_stream.clear()", converter)
        self.assertIn("original_attribute_declarations.clear()", converter)
        self.assertIn("add_executable(hulk_export_native_models ../ci/eor_export_native_models.cpp)", cmake)
        exporter_target = cmake.split("add_executable(hulk_export_native_models", 1)[1].split("target_compile_definitions", 1)[0]
        self.assertIn("target_link_libraries(hulk_export_native_models PRIVATE", exporter_target)
        self.assertIn("hulk_eor_native_asset_conversion", exporter_target)
        package_test = cmake.split("add_executable(eor_native_pc_package_test", 1)[1].split("add_test(NAME eor_native_pc_package_test", 1)[0]
        self.assertIn("target_link_libraries(eor_native_pc_package_test PRIVATE", package_test)
        self.assertIn("hulk_eor_native_pc_resources", package_test)
        testing_block = cmake.split("if(HULK_NATIVE_RESOURCE_EXPORT_ONLY)", 1)[1].split("return()", 1)[0]
        self.assertLess(testing_block.index("enable_testing()"),
                        testing_block.index("add_test(NAME eor_native_pc_package_test"))

    def test_native_pcm_output_is_independent_of_console_audio_resources(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        for source in ("src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
                       "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma.cpp",
                       "src/eor_fsb3_xma_stub.cpp"):
            self.assertNotIn(source, core)
        windows_audio = cmake.split("# Native PC output accepts decoded PCM only", 1)[1].split("endif()", 1)[0]
        self.assertIn("src/eor_native_pcm_audio_xaudio2.cpp", windows_audio)
        self.assertIn("xaudio2", windows_audio)
        source = (ROOT / "native_port/src/eor_native_pcm_audio_xaudio2.cpp").read_text(encoding="utf-8")
        for forbidden in ("eor_fmod_project.h", "eor_fsb3", "eor_archive.h", "xex_guest", "rex/"):
            self.assertNotIn(forbidden, source)
        test = (ROOT / "ci/eor_native_audio_pcm_test.cpp").read_text(encoding="utf-8")
        self.assertIn("ValidNativePcm16", test)
        self.assertIn("NativePcmXAudio2Output", test)

    def test_diligent_avx2_is_explicit_and_scoped(self):
        cmake = (ROOT / "native_port" / "CMakeLists.txt").read_text(encoding="utf-8")
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        audit = (ROOT / "ci" / "audit_hulk_cpu_baseline.py").read_text(encoding="utf-8")
        self.assertIn('option(HULK_NATIVE_AVX2 "Enable AVX2 for Diligent Vulkan backend only', cmake)
        self.assertIn('target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE /arch:AVX2)', cmake)
        self.assertIn('target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE -mavx2)', cmake)
        self.assertIn('[switch]$Avx2', build)
        self.assertIn("-DHULK_NATIVE_AVX2=ON", build)
        self.assertIn("--allow-diligent-avx2", build)
        self.assertIn("allow_diligent_avx2", audit)

    def test_xenos_gamma_component_mask_reaches_every_production_pso_callsite(self):
        source_root = ROOT / "native_port" / "src"
        stale = ("original_xbox_cube_gamma_mask", "xbox_cube_gamma_mask")
        offenders = []
        for path in source_root.rglob("*"):
            if path.suffix not in (".h", ".hpp", ".cpp", ".cc"):
                continue
            content = path.read_text(encoding="utf-8")
            if any(symbol in content for symbol in stale):
                offenders.append(path.relative_to(ROOT).as_posix())
        self.assertEqual(offenders, [], "stale 16-bit gamma mask identifiers remain: " + ", ".join(offenders))

        pipeline = (source_root / "eor_diligent_original_pipeline.cpp").read_text(encoding="utf-8")
        pass_header = (source_root / "eor_diligent_original_pipeline.h").read_text(encoding="utf-8")
        shader_header = (source_root / "eor_diligent_spirv_shaders.h").read_text(encoding="utf-8")
        shader_impl = (source_root / "eor_diligent_spirv_shaders.cpp").read_text(encoding="utf-8")
        lowerer = (source_root / "eor_spirv_cube_gamma.h").read_text(encoding="utf-8")
        self.assertIn("pass.original_xenos_gamma_component_mask,pass.original_rect_list", pipeline)
        self.assertIn("uint64_t original_xenos_gamma_component_mask=0", pass_header)
        self.assertIn("uint64_t xenos_gamma_component_mask=0", shader_header)
        self.assertIn("std::tuple<aot::Digest,aot::Stage,uint64_t", shader_impl)
        self.assertIn("uint64_t gamma_components_per_slot", lowerer)
        self.assertIn("handled!=gamma_components_per_slot", lowerer)

    def test_original_archive_candidate_search_includes_all_verified_usa_index_variants(self):
        layout = (ROOT / "native_port/src/eor_original_archive_layout.h").read_text(encoding="utf-8")
        test = (ROOT / "ci/eor_original_archive_layout_test.cpp").read_text(encoding="utf-8")
        self.assertIn('"index(1).ind","index(2).ind","index(3).ind"', layout)
        self.assertIn('has(root/"index(3).ind",root/"DATA"/"XENON")', test)

    def test_native_dataset_group_codec_preserves_opaque_bodies_and_source_order(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        native_core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        self.assertIn("src/eor_dataset_group_codec.cpp", native_core)
        self.assertIn("eor_dataset_group_codec_test", cmake)
        self.assertIn("src/eor_dataset_deflate.cpp", native_core)
        self.assertIn("eor_dataset_deflate_test", cmake)

        header = (ROOT / "native_port/src/eor_dataset_group_codec.h").read_text(encoding="utf-8")
        source = (ROOT / "native_port/src/eor_dataset_group_codec.cpp").read_text(encoding="utf-8")
        self.assertIn("Record bodies remain opaque byte ranges", header)
        self.assertIn("group_stream begins at the first NUL-terminated group name",
                      header.replace("`", ""))
        self.assertIn("duplicate resource ID within group", source)
        self.assertIn("record body exceeds remaining payload", source)
        self.assertIn("output.insert(output.end(), body.begin(), body.end())", source)
        self.assertNotIn("std::byteswap", source)

    def test_native_dataset_archive_is_pinned_and_owned_by_original_arc_runtime(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        archive_source = cmake.split(
            "function(hulk_add_eor_native_pc_archive_source_target)", 1
        )[1].split("endfunction()", 1)[0]
        self.assertIn("src/eor_native_dataset_archive.cpp", archive_source)

        archive_h = (ROOT / "native_port/src/eor_native_dataset_archive.h").read_text(encoding="utf-8")
        archive_cpp = (ROOT / "native_port/src/eor_native_dataset_archive.cpp").read_text(encoding="utf-8")
        runtime_h = (ROOT / "native_port/src/eor_native_pc_original_arc_game_runtime.h").read_text(encoding="utf-8")
        runtime_cpp = (ROOT / "native_port/src/eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        self.assertIn("kUsaDatasetResourceCount = 1114u", archive_h)
        self.assertIn("Index::LoadPinnedUsa(index_path)", archive_cpp)
        self.assertIn('location.directory / "DATASETS.ARC"', archive_cpp)
        self.assertIn("ArchiveCoversIndexedGroup(group->second, resolved_archive)", archive_cpp)
        self.assertIn("ReadPackedResource", archive_h + archive_cpp)
        # Require the stronger index-hash-verified wrapper, not bare decoding.
        self.assertIn("DecodeIndexedDatasetResource(packed, resource_id, limits)", archive_cpp)
        deflate_cpp = (ROOT / "native_port/src/eor_dataset_deflate.cpp").read_text(encoding="utf-8")
        self.assertIn("DecodeDatasetResource(packed_resource, limits)", deflate_cpp)
        self.assertIn("ArchiveResourceHash(decoded.resource_name) != expected_resource_hash", deflate_cpp)
        self.assertIn("ReadDecodedResource", archive_h + archive_cpp)
        self.assertIn("DatasetResourceCount()", runtime_h)
        self.assertIn("ReadPackedDatasetResource", runtime_h)
        self.assertIn("ReadDecodedDatasetResource", runtime_h + runtime_cpp)
        self.assertIn("OriginalDatasetArchive::OpenFromArchiveDirectory(", runtime_cpp)
        self.assertIn("found->models.parent_path()", runtime_cpp)
        self.assertIn("location.directory", archive_cpp)
        self.assertNotIn("pc2008_mod", archive_h + archive_cpp + runtime_h + runtime_cpp)

    def test_native_havok_packfile_core_is_independent_of_index_arc_reader(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        header = (ROOT / "native_port/src/eor_havok_packfile.h").read_text(encoding="utf-8")
        compat_header = (ROOT / "native_port/src/eor_havok_archive_compat.h").read_text(encoding="utf-8")
        native_core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        archive_compat = cmake.split("add_library(hulk_original_archive_compat STATIC", 1)[1].split(")", 1)[0]
        self.assertIn("src/eor_havok_packfile.cpp", native_core)
        self.assertNotIn("src/eor_havok_archive_compat.cpp", native_core)
        self.assertIn("src/eor_havok_archive_compat.cpp", archive_compat)
        self.assertNotIn('#include "eor_archive.h"', header)
        self.assertNotIn("ReadIndexedMopp", header)
        self.assertNotIn("ReadIndexedTyped", header)
        self.assertNotIn("ReadIndexed(", header)
        self.assertIn('#include "eor_archive.h"', compat_header)
        self.assertIn("ReadIndexedMopp", compat_header)
        self.assertIn("ReadIndexedTyped", compat_header)
        self.assertIn("ReadIndexed(", compat_header)


    def test_original_arc_game_runtime_is_native_and_compiled_into_zero_xbox_graph(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        runtime_h = (ROOT / "native_port/src/eor_native_pc_original_arc_game_runtime.h").read_text(encoding="utf-8")
        runtime_cpp = (ROOT / "native_port/src/eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        residency_h = (ROOT / "native_port/src/eor_diligent_archive_texture_residency.h").read_text(encoding="utf-8")
        residency_cpp = (ROOT / "native_port/src/eor_diligent_archive_texture_residency.cpp").read_text(encoding="utf-8")
        for source in (
            "src/eor_diligent_mesh_buffers.cpp",
            "src/eor_diligent_texture.cpp",
            "src/eor_diligent_xenos_textures.cpp",
            "src/eor_diligent_archive_texture_residency.cpp",
            "src/eor_native_pc_original_arc_game_runtime.cpp",
        ):
            self.assertIn(source, cmake)
        target = cmake.split("function(hulk_add_eor_native_pc_archive_runtime_target)", 1)[1].split("endfunction()", 1)[0]
        self.assertIn("hulk_eor_native_pc_archive_source", target)
        self.assertIn("hulk_native_core", target)
        self.assertIn("Diligent-GraphicsEngineVkInterface", target)
        for forbidden in ("eor_xdk_draw_capture.cpp", "eor_aot_draw_bridge.cpp",
                          "eor_diligent_runtime_texture_upload.cpp",
                          "xex_guest_runtime_api.cpp", "rex/runtime"):
            self.assertNotIn(forbidden, target + residency_cpp)
        for required in (
            "Index::LoadPinnedUsaGraphicsArchive",
            "models->second.size()!=4174u",
            "texture_group->second.size()!=6669u",
            "streams->second.size()!=5836u",
            "ArchiveCoversIndexedGroup(models->second,found->models)",
            "ArchiveCoversIndexedGroup(texture_group->second,found->textures)",
            "ArchiveCoversIndexedGroup(streams->second,found->streams)",
            "OriginalXboxTextureAssets::OpenPinnedUsa",
            "std::make_unique<ArchiveModelSource>",
            "std::make_unique<NativeWorldStream>",
            "indexed_model_hashes",
            "World-model request hash is not present in the authenticated USA Models index",
            "IsIndexedOriginalModelHash",
            "ResidentModel",
            "LastUploadedModel",
            "RetryFailed",
            "LoadSurfaceTextureCandidates",
            "resident->original_surface_candidates",
            "state_->texture_assets->LoadSurfaceCandidates",
        ):
            self.assertIn(required, runtime_cpp)
        self.assertIn("UploadVerifiedOriginalTexture", residency_cpp)
        self.assertIn("IDeviceContext", runtime_h)
        wait = runtime_cpp.index("immediate_context->WaitForIdle()")
        stop_world = runtime_cpp.index("world_stream.reset()", wait)
        clear_textures = runtime_cpp.index("texture_residency->Clear()", stop_world)
        release_assets = runtime_cpp.index("texture_assets.reset()", clear_textures)
        self.assertLess(wait, stop_world)
        self.assertLess(stop_world, clear_textures)
        self.assertLess(clear_textures, release_assets)
        self.assertNotIn("device->IdleGPU()", runtime_cpp)
        self.assertIn("NativeCube", residency_cpp)
        self.assertIn("IsVerifiedOriginalArchiveTextureRequest", residency_cpp)
        self.assertIn("ArchiveTextureRetention", residency_cpp)
        self.assertIn("pinned_usa_index", residency_cpp)
        self.assertIn("absolute_source_offsets_proven", residency_cpp)
        self.assertNotIn("xdk::RuntimePixelImage", residency_h + residency_cpp)
        self.assertIn("IsVerifiedOriginalArchiveTextureRequest", residency_h)
        self.assertNotIn("BindMaterial(", residency_h + residency_cpp)
        self.assertNotIn("NativeWorldStream& WorldStream()", runtime_h)
        self.assertNotIn("DiligentMeshUploadBackend& MeshUploadBackend()", runtime_h)
        lease = runtime_cpp.split("struct ResidentModelLease", 1)[1].split("};", 1)[0]
        self.assertLess(
            lease.index("std::shared_ptr<gpu::DiligentMeshUploadBackend> backend"),
            lease.index("std::shared_ptr<const model::UploadedOriginalModel> resident"),
        )
        self.assertIn("lease->backend=state_->mesh_upload", runtime_cpp)
        self.assertIn("lease->resident=std::move(resident)", runtime_cpp)
        self.assertIn("std::shared_ptr<const model::UploadedOriginalModel>(lease,value)", runtime_cpp)
        self.assertIn("textures::OriginalTextureBatch", runtime_h)
        self.assertIn("state_->indexed_model_hashes.contains(hash)", runtime_cpp)
        self.assertIn("if(!resident)", runtime_cpp)
        self.assertIn("eor_native_pc_original_arc_runtime_test", cmake)
        self.assertIn("hulk_add_eor_native_pc_archive_runtime_target()", cmake)


    def test_havok_counter_first_finish_tags_require_only_touched_ranges(self):
        source = (ROOT / "native_port/src/eor_havok_native_finish_dispatch.cpp").read_text(encoding="utf-8")
        cases = (
            ("if(tag==1u || tag==2u)", "if(tag==4u)", "0x78u"),
            ("if(tag==4u)", "if(tag==5u)", "0x59u"),
            ("if(tag==8u)", "if(tag==9u)", "0x7eu"),
            ("if(tag==9u)", "if(tag==10u)", "0x7eu"),
            ("// CP356 tag 7:", "} catch(...)", "0x7eu"),
        )
        for start, end, terminal_size in cases:
            with self.subTest(start=start):
                begin = source.index(start)
                body = source[begin:source.index(end, begin)]
                counter = body.index("ResolveLocked(state_address,4u)")
                incomplete = body.index("if(remaining!=0u)")
                terminal = body.index(f"ResolveLocked(state_address,{terminal_size})")
                self.assertLess(counter, incomplete)
                self.assertLess(incomplete, terminal)
        test_source = (ROOT / "ci/eor_native_havok_job_queue_test.cpp").read_text(encoding="utf-8")
        self.assertIn("TestCp359CounterOnlyMappings();", test_source)
        self.assertIn("Terminal completion needs the larger state footprint", test_source)

    def test_diligent_mesh_upload_backend_serializes_external_resident_release(self):
        source = (ROOT / "native_port/src/eor_diligent_mesh_buffers.cpp").read_text(encoding="utf-8")
        state = source.split("struct DiligentMeshUploadBackend::State", 1)[1].split("};", 1)[0]
        self.assertIn("mutable std::mutex mutex", state)
        method_patterns = (
            r"uint64_t DiligentMeshUploadBackend::Create\(.*?\n\}",
            r"uint64_t DiligentMeshUploadBackend::UploadPrimitiveIndices\(.*?\n\}",
            r"void DiligentMeshUploadBackend::ReleaseBuffer\(.*?\n\}",
            r"Diligent::IBuffer\* DiligentMeshUploadBackend::FindBuffer\(.*?\n\}",
            r"uint32_t DiligentMeshUploadBackend::KindOf\(.*?\n\}",
            r"uint32_t DiligentMeshUploadBackend::MaxIndexOf\(.*?\n\}",
            r"uint32_t DiligentMeshUploadBackend::MinIndexOf\(.*?\n\}",
            r"bool DiligentMeshUploadBackend::IndexWindowInRange\(.*?\n\}",
            r"size_t DiligentMeshUploadBackend::LiveBufferCount\(.*?\n\}",
        )
        for pattern in method_patterns:
            with self.subTest(method=pattern.split("::", 1)[-1].split(r"\(", 1)[0]):
                match = re.search(pattern, source, re.S)
                self.assertIsNotNone(match)
                self.assertIn("std::lock_guard lock(state_->mutex);", match.group(0))
        self.assertIn("This logical handle is not yet returned to a caller", source)
        self.assertIn("The logical handle was never published to a caller", source)
        header = (ROOT / "native_port/src/eor_diligent_mesh_buffers.h").read_text(encoding="utf-8")
        self.assertIn("while the caller keeps the owning", header)
        runtime = (ROOT / "native_port/src/eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        lease = runtime.split("struct ResidentModelLease", 1)[1].split("};", 1)[0]
        self.assertLess(
            lease.index("std::shared_ptr<gpu::DiligentMeshUploadBackend> backend"),
            lease.index("std::shared_ptr<const model::UploadedOriginalModel> resident"),
        )
        self.assertIn("std::shared_ptr<const model::UploadedOriginalModel>(lease,value)", runtime)


    def test_native_pc_and_arc_runtime_share_one_mesh_upload_backend_target(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertEqual(cmake.count("src/eor_diligent_mesh_buffers.cpp"), 1)
        backend = cmake.split(
            "function(hulk_add_eor_native_mesh_upload_backend_target)", 1
        )[1].split("endfunction()", 1)[0]
        self.assertIn("add_library(hulk_eor_native_mesh_upload_backend STATIC", backend)
        self.assertIn("hulk_native_core", backend)
        self.assertIn("Diligent-GraphicsEngineVkInterface", backend)
        consumers = (
            "hulk_add_eor_native_gpu_target",
            "hulk_add_eor_native_pc_gpu_target",
            "hulk_add_eor_native_pc_archive_runtime_target",
        )
        for consumer in consumers:
            with self.subTest(consumer=consumer):
                body = cmake.split(f"function({consumer})", 1)[1].split("endfunction()", 1)[0]
                self.assertIn("hulk_add_eor_native_mesh_upload_backend_target()", body)
                self.assertIn("hulk_eor_native_mesh_upload_backend", body)
                self.assertNotIn("src/eor_diligent_mesh_buffers.cpp", body)


if __name__ == "__main__":
    unittest.main()
