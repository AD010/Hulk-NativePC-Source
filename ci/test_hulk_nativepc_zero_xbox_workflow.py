#!/usr/bin/env python3
"""Protect the unified NativePC Windows build and isolated original-PC bridge."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW_PATH = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"
CMAKE_PATH = ROOT / "native_port" / "CMakeLists.txt"


class NativePcWorkflowTests(unittest.TestCase):
    def test_native_process_capture_splits_all_windows_line_endings(self):
        capture = (ROOT / "ci" / "hulk_native_process_capture.ps1").read_text(encoding="utf-8")
        builder = (ROOT / "ci" / "build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        splitter = r"'\r\n|\n|\r'"
        legacy_splitter = r"'\r?\n'"
        self.assertIn(splitter, capture)
        self.assertNotIn(legacy_splitter, capture)
        self.assertEqual(builder.count(splitter), 3)
        self.assertNotIn(legacy_splitter, builder)

    def test_pdata_heap_gate_preserves_disputed_address_evidence_without_roles(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        audit = (ROOT / "ci" / "audit_usa_segment_manager_targets.py").read_text(encoding="utf-8")
        for marker in (
            "$heap = $pdata.eor_disputed_address_ownership",
            "$heap.addresses.Count -ne 15",
            "$heap.semantic_role_assignment -ne 'none'",
            "$unreadable.Count -ne 0",
            "$heap.all_observations_complete -ne $true",
            "$_.matches_historical_expectation",
            "[HULK/USA-ADDRESS-MAP]",
            "[HULK/USA-ADDRESS]",
        ):
            with self.subTest(marker=marker):
                self.assertIn(marker, workflow)
        self.assertIn('"semantic_role_assignment":"none"', audit)
        self.assertIn("$heap.all_observations_complete -ne $true",workflow)
        self.assertNotIn("$expectedAddressWords",workflow)
        self.assertIn("matches_historical_expectation",audit)
        self.assertIn('"historical_match_count"',audit)

    def test_main_pushes_run_xexrecomp_candidate_and_keep_host_manual(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        header, jobs = workflow.split("\njobs:\n", 1)
        self.assertIn("push:", header)
        self.assertIn("branches: [main]", header)
        self.assertIn("'ci/**'", header)
        self.assertIn("'native_port/**'", header)
        self.assertIn("workflow_dispatch:", header)
        self.assertIn("default: native_host", header)
        self.assertNotIn("pull_request:", workflow)
        job_ids = re.findall(r"^  ([a-z_0-9]+):\s*$", jobs, re.M)
        self.assertEqual(job_ids, ["native_host", "native_recomp_candidate"])

        host = jobs.split("  native_host:", 1)[1].split(
            "  native_recomp_candidate:", 1
        )[0]
        candidate = jobs.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("github.event_name == 'workflow_dispatch'", host)
        self.assertNotIn("github.event_name == 'push'", host)
        self.assertIn("inputs.target == 'native_host'", host)
        self.assertIn("-DHULK_NATIVE_CORE_ONLY=ON", host)
        self.assertIn("eor_havok_native_object_sidecars_test", host)
        self.assertIn("eor_havok_dataset_entry_test", host)
        self.assertIn("eor_havok_packfile_test", host)
        self.assertIn("eor_native_havok_solver_export_test", host)
        self.assertIn("eor_havok_native_object_sidecars_test", host)
        self.assertIn("eor_havok_dataset_entry_test", host)
        self.assertIn("eor_native_havok_solver_export_test", host)
        self.assertIn("eor_havok_(packfile|dataset_entry|native_object_sidecars)_test", host)

        # The host-only job may consume the authenticated USA XEX transiently
        # to regenerate metadata-only class registrations. It must delete both
        # input images before any host build/package stage; the resulting
        # zero-Xbox runtime/package must not contain either input.
        catalog_start = host.index("      - name: Generate authenticated USA class registry table")
        catalog_end = host.index("      - name: Configure isolated Win32 Vulkan", catalog_start)
        catalog_step = host[catalog_start:catalog_end]
        host_without_catalog_input = host[:catalog_start] + host[catalog_end:]
        self.assertIn("default.xex", catalog_step)
        self.assertIn("restore_usa_mapped_image.py", catalog_step)
        self.assertIn("generate_usa_native_class_catalog.py", catalog_step)
        self.assertIn("Remove-Item -LiteralPath $mapped -Force", catalog_step)
        self.assertIn("Remove-Item -LiteralPath $xex -Force", catalog_step)
        self.assertIn("callbacks remain opaque PPC tokens", catalog_step)
        self.assertNotIn("default.xex", host_without_catalog_input)
        self.assertNotIn("AllowTransitionalXexGuest", host)

        self.assertIn("github.event_name == 'workflow_dispatch'", candidate)
        self.assertIn("inputs.target == 'native_recomp_candidate'", candidate)
        self.assertIn("github.event_name == 'push'", candidate)
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", candidate)
        self.assertIn("python -m py_compile ci/test_hulk_nativepc_direct_xexrecomp_cmake.py", workflow)
        self.assertIn("DiligentGraphics/DiligentCore", candidate)
        self.assertIn("HULK_PINNED_XEX_SHA256", candidate)
        self.assertIn("'-BuildOnly'", candidate)
        self.assertIn("first-Present claim made", candidate)
        publish_step = candidate.split(
            "      - name: Publish QA candidate (disabled until first Present certification)",1
        )[1]
        self.assertIn("if: false", publish_step)
        self.assertNotIn("gh release upload hulk-ci-input-on-publish $publish", candidate)
        self.assertNotIn("gh release upload hulk-ci-input-on-publish $workerCopy", candidate)
        self.assertIn("default.xex", candidate)
        self.assertNotIn("pc2008", workflow.casefold())
        self.assertIn("cancel-in-progress: false", workflow)
        self.assertIn("Preserve sanitized build diagnostics as a downloadable Actions artifact", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertIn("hulk-nativepc-build-diagnostics-sanitized.log", workflow)
        self.assertIn("raw log remains private.", workflow)

    def test_owner_registry_and_vm_pool_candidate_sources_are_provenance_quarantined(self):
        paths = (
            "eor_ordered_table_insert.h",
            "eor_original_owner_registry_table.h",
            "eor_original_owner_registry_lifecycle.h",
            "eor_original_owner_registry_teardown.h",
            "eor_original_owner_registry_storage.h",
            "eor_original_owner_registry_guarded.h",
            "eor_original_owner_registry.h",
            "eor_original_vm_heap_backend.h",
            "eor_original_vm_pool_lifecycle.h",
            "eor_original_vm_pool_sweep.h",
            "eor_original_vm_value_heap.h",
        )
        for name in paths:
            source = (ROOT / "native_port" / "src" / name).read_text(encoding="utf-8")
            self.assertIn("SOURCE-PROVENANCE QUARANTINE (CP377/CP382", source, name)
            self.assertIn("synthetic regression coverage only", source, name)
            self.assertIn("not the retail executable", source, name)

    def test_cp377_pe_file_offsets_are_used_and_legacy_ppc_claims_withdrawn(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        self.assertNotIn(
            "      - name: Run section-correct USA PE import, indexed-UP and owner audits",
            workflow,
        )
        self.assertIn("CANDIDATE_EVIDENCE_WITHDRAWN_FOR_LAYOUT_REAUDIT", workflow)
        self.assertIn("CP383 static PPC32BE disassembly with direct/indirect transfer inventory", workflow)
        self.assertIn("Run authenticated USA PE file-image and TU1 audits", workflow)
        self.assertIn("python -m pip install --disable-pip-version-check 'capstone==5.0.9'", workflow)
        self.assertIn("CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs", workflow)
        self.assertIn("bytes.fromhex('60000000')", workflow)
        self.assertIn("python ci/audit_usa_tu1_hook_sites.py --mapped-image $mapped --json-out $tu1HookReport", workflow)
        self.assertIn("PASS_PE_FILE_IMAGE_SECTION_MAPPING_WITH_EXPLICIT_OWNER_KINDS", workflow)
        self.assertIn("decrypted_pe_file_image_section_raw_offsets", workflow)
        self.assertIn("$cpResearchRef = 'a0f59a6de288f749fffd0385188e2b2ee7bad087'", workflow)
        self.assertIn("test_usa_owner_registry_pe_reaudit_382.py", workflow)
        self.assertIn("test_usa_owner_registry_ppc32be_disassembly_383.py", workflow)
        self.assertIn("audit_usa_owner_registry_pe_file_image_382.py", workflow)
        self.assertIn("audit_usa_owner_registry_ppc32be_disassembly_383.py", workflow)
        self.assertIn("$cp382Upload $cp383Upload", workflow)
        self.assertIn("CP382 corrected owner-registry/VM-pool source windows", workflow)
        self.assertIn("python ci/audit_usa_segment_manager_targets.py --mapped-image $mapped --output $usaPdataAudit", workflow)
        self.assertIn("$heap.semantic_role_assignment -ne 'none'", workflow)
        self.assertIn("$heap.all_observations_complete -ne $true", workflow)
        self.assertIn("$pdata.pdata_function_count -ne 31053", workflow)
        self.assertIn("audit_usa_owner_registry_pe_file_image_382.py') $mapped --json-out $cp382Report", workflow)
        self.assertIn("audit_usa_owner_registry_ppc32be_disassembly_383.py') $mapped --json-out $cp383Report", workflow)
        self.assertNotIn("audit_usa_ppc32be_disassembly_383.py --mapped-image $mapped", workflow)

    def test_transitional_xexrecomp_candidate_is_never_zero_xbox_or_certified(self):
        builder = (ROOT / "ci" / "build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("[switch]$AllowXexRecompQaCandidate", builder)
        self.assertIn("if (-not $AllowXexRecompQaCandidate)", builder)
        self.assertIn("not a zero-Xbox NativePC build", builder)
        self.assertIn("requires Xbox-format runtime services", builder)
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        self.assertIn("-AllowXexRecompQaCandidate", workflow)
        packer = (ROOT / "native_port" / "recompiler" / "tools" / "package_xexrecomp_qa.py").read_text(encoding="utf-8")
        self.assertIn('"runtime_status":"xexrecomp_usa_qa_candidate"', packer)
        self.assertIn('"gameplay_certified":False', packer)
        self.assertIn('"zero_xbox_compatible":False', packer)
        self.assertIn('"guest_runtime":"Xbox360XEXRecomp"', packer)
        self.assertIn('add("incredible_hulk.exe",exe)', packer)
        self.assertIn("eor_offline/", packer)

    def test_static_guest_is_built_into_one_executable_with_portable_cpu_floor(self):
        cmake = (ROOT / "native_port" / "recompiler" / "CMakeLists.txt").read_text(encoding="utf-8")
        start = cmake.index("add_xex_image(incredible_hulk default.xex")
        end = cmake.index("# Produce the exact USA function-import inventory", start)
        product = cmake[start:end]
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml ${GAME_PARTITIONS} game)", product)
        self.assertIn("if(NOT TARGET incredible_hulk)", product)
        self.assertIn("if(TARGET incredible_hulk_code)", product)
        self.assertIn("unexpectedly created a split incredible_hulk_code DLL target", product)

        patcher = (ROOT / "native_port" / "recompiler" / "tools" / "patch_sdk_static_dispatch.py").read_text(encoding="utf-8")
        self.assertIn("add_executable(${target} WIN32 ${XEX_RUNTIME_SOURCES} ${XEX_HOST_SOURCES} ${GAME_SOURCES}", patcher)
        self.assertIn("${GEN_SOURCES} ${GEN}/image_sha1.cpp", patcher)
        self.assertIn("COMPILE_DEFINITIONS HULK_XEX_STATIC_BUILTIN", patcher)
        self.assertIn("-march=x86-64", patcher)
        self.assertIn("-mno-avx", patcher)
        self.assertIn("-mno-avx2", patcher)
        self.assertIn("CMAKE_DEPENDENCY_NEW = \"    add_dependencies(${target} recompile_${target})\"", patcher)
        self.assertIn("CMAKE_DEFINES_NEW", patcher)
        self.assertIn("CMAKE_LINK_OPTIONS_NEW", patcher)
        self.assertIn('CMAKE_DLL_BLOCK_MARKER = "# Without a C runtime: the executable passes on what the code calls."', patcher)
        self.assertIn('start = source.find(CMAKE_DLL_BLOCK_MARKER)', patcher)
        self.assertIn('source = source[:start] + source[end:]', patcher)
        self.assertIn('if "add_library(${target}_code SHARED" in source or "${GEN}/code.lib" in source:', patcher)
        self.assertIn('raise ValueError("XexRecomp.cmake still contains a generated game-code DLL target")', patcher)

    def test_pc_gpu_only_native_resource_graph_remains_independent(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        self.assertIn("option(HULK_NATIVE_EOR_PC_GPU_ONLY", cmake)
        self.assertIn("HULK_NATIVE_EOR_PC_GPU_ONLY requires HULK_NATIVE_EOR_VULKAN_ONLY=ON", cmake)
        start = cmake.index("    if(HULK_NATIVE_EOR_PC_GPU_ONLY)\n")
        end = cmake.index("    # Original EoR archives", start)
        pc_only = cmake[start:end]
        self.assertIn("hulk_add_eor_native_pc_gpu_target()", pc_only)
        self.assertIn("hulk_add_eor_native_pc_archive_runtime_target()", pc_only)
        self.assertIn("eor_native_pc_game_data_test", pc_only)
        self.assertIn("eor_native_pc_archive_source_test", pc_only)
        self.assertIn("eor_native_pc_original_arc_runtime_test", pc_only)
        self.assertIn("eor_native_pc_texture_source_test", pc_only)
        self.assertIn("eor_native_pc_aot_shader_bank_test", pc_only)
        self.assertIn("return()", pc_only)
        for forbidden in (
            "hulk_add_eor_native_resources_target()",
            "hulk_add_eor_native_gpu_target()",
            "hulk_add_original_archive_compat()",
            "eor_xdk_draw_capture.cpp",
            "eor_aot_draw_bridge.cpp",
            "xex_guest_runtime_api.cpp",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden, pc_only)

    def test_nativepc_runtime_resolves_aot_banks_from_root_or_offline_folder(self):
        game_data = (ROOT / "native_port" / "src" / "eor_native_pc_game_data.cpp").read_text(encoding="utf-8")
        for required in (
            'root/"eor_offline"/filename',
            'ResolveNativePcAotFile(root_,"hulk_shader_bank.bin")',
            'ResolveNativePcAotFile(root_,"HEORMAT2.bin")',
            'ResolveNativePcAotFile(root_,"HEORREF1.bin")',
            'ResolveNativePcAotFile(root_,"HEORSMP1.bin")',
        ):
            with self.subTest(required=required):
                self.assertIn(required, game_data)

    def test_pc_gpu_target_uses_shared_native_mesh_backend_and_package_sources(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        backend_start = cmake.index("function(hulk_add_eor_native_mesh_upload_backend_target)")
        backend_end = cmake.index("endfunction()", backend_start)
        backend = cmake[backend_start:backend_end]
        self.assertIn("add_library(hulk_eor_native_mesh_upload_backend STATIC", backend)
        self.assertIn("src/eor_diligent_mesh_buffers.cpp", backend)
        self.assertEqual(cmake.count("src/eor_diligent_mesh_buffers.cpp"), 1)

        start = cmake.index("function(hulk_add_eor_native_pc_gpu_target)")
        end = cmake.index("endfunction()", start)
        target = cmake[start:end]
        self.assertIn("hulk_add_eor_native_mesh_upload_backend_target()", target)
        self.assertIn("hulk_eor_native_mesh_upload_backend", target)
        self.assertNotIn("src/eor_diligent_mesh_buffers.cpp", target)
        for source in (
            "src/eor_diligent_pc_texture.cpp",
            "src/eor_diligent_pc_dds_upload.cpp",
            "src/eor_diligent_pc_texture_residency.cpp",
            "src/eor_native_pc_game_data.cpp",
            "src/eor_diligent_spirv_shaders.cpp",
            "src/eor_native_pc_aot_shader_package.cpp",
            "src/eor_native_pc_game_runtime.cpp",
        ):
            self.assertIn(source, target)
        for required in (
            "hulk_eor_native_pc_resources",
            "hulk_native_core",
            "Diligent-GraphicsEngineVkInterface",
            "Diligent-Common",
        ):
            self.assertIn(required, target)
        self.assertNotIn("hulk_eor_native_pc_archive_source", target)
        for forbidden in (
            "eor_xdk_draw_capture.cpp",
            "eor_aot_draw_bridge.cpp",
            "eor_diligent_original_pipeline.cpp",
            "eor_xenos_texture_mips.cpp",
            "eor_guest_memory.cpp",
            "xex_guest_runtime_api.cpp",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden, target)

    def test_nativepc_owns_a_real_independent_win32_window(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        window_h = (ROOT / "native_port" / "src" / "eor_native_pc_win32_window.h").read_text(encoding="utf-8")
        window_cpp = (ROOT / "native_port" / "src" / "eor_native_pc_win32_window.cpp").read_text(encoding="utf-8")
        window_test = (ROOT / "ci" / "eor_native_pc_win32_window_test.cpp").read_text(encoding="utf-8")
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        direct_builder = (ROOT / "ci" / "build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")

        host_start = cmake.index("function(hulk_add_eor_vulkan_host_target)")
        host_end = cmake.index("endfunction()", host_start)
        host = cmake[host_start:host_end]
        self.assertIn("src/eor_native_pc_win32_window.cpp", host)
        self.assertIn("eor_native_pc_win32_window_test", cmake)
        self.assertIn("target_link_libraries(eor_native_pc_win32_window_test PRIVATE", cmake)
        self.assertIn("eor_native_pc_win32_window_test", workflow)
        self.assertIn("pc_win32_window_test", workflow)
        self.assertIn("'eor_native_pc_win32_window_test'", direct_builder)
        self.assertIn("eor_native_pc_win32_window_test)        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_havok_worker_audit_uses_corrected_pe_bytes_and_stays_candidate_only(self):
        audit = (ROOT / "ci" / "audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        tests = (ROOT / "ci" / "test_audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")

        self.assertIn("pe.file_offset(va, 4)", audit)
        self.assertIn("pe.read_va(start, end - start)", audit)
        self.assertIn("EXPECTED_PDATA_FUNCTIONS = 31053", audit)
        self.assertIn("STATIC_SECTION_CORRECT_CANDIDATE_DISASSEMBLY", audit)
        self.assertIn('"semantic_role": "UNASSIGNED"', audit)
        self.assertIn('"havok_worker_runtime_integrated": False', audit)
        self.assertNotIn("va - IMAGE_BASE", audit)
        self.assertNotIn("va_slice(image", audit)

        self.assertIn("PointerToRawData", tests)
        self.assertIn("test_ppc_window_disassembly_uses_raw_file_bytes_and_owner_joins", tests)
        self.assertIn("test_candidate_data_words_are_read_from_raw_section_pointer", tests)
        self.assertIn("python ci/test_audit_usa_havok_worker_dispatch.py", workflow)
        self.assertIn("audit_usa_havok_worker_dispatch.py --pe-file-image $mapped", workflow)
        self.assertIn("$havokName", workflow)
        self.assertIn("CP335/CP336/CP340 Havok worker/context/task PPC evidence", workflow)
        self.assertIn("$havokUpload", workflow)

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_havok_worker_audit_uses_corrected_pe_bytes_and_stays_candidate_only(self):
        audit = (ROOT / "ci" / "audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        tests = (ROOT / "ci" / "test_audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")

        self.assertIn("pe.file_offset(va, 4)", audit)
        self.assertIn("pe.read_va(start, end - start)", audit)
        self.assertIn("EXPECTED_PDATA_FUNCTIONS = 31053", audit)
        self.assertIn("STATIC_SECTION_CORRECT_CANDIDATE_DISASSEMBLY", audit)
        self.assertIn('"semantic_role": "UNASSIGNED"', audit)
        self.assertIn('"havok_worker_runtime_integrated": False', audit)
        self.assertNotIn("va - IMAGE_BASE", audit)
        self.assertNotIn("va_slice(image", audit)

        self.assertIn("PointerToRawData", tests)
        self.assertIn("test_ppc_window_disassembly_uses_raw_file_bytes_and_owner_joins", tests)
        self.assertIn("test_candidate_data_words_are_read_from_raw_section_pointer", tests)
        self.assertIn("python ci/test_audit_usa_havok_worker_dispatch.py", workflow)
        self.assertIn("audit_usa_havok_worker_dispatch.py --pe-file-image $mapped", workflow)
        self.assertIn("$havokName", workflow)
        self.assertIn("CP335/CP336/CP340 Havok worker/context/task PPC evidence", workflow)
        self.assertIn("$havokUpload", workflow)

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)
        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_havok_worker_audit_uses_corrected_pe_bytes_and_stays_candidate_only(self):
        audit = (ROOT / "ci" / "audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        tests = (ROOT / "ci" / "test_audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")

        self.assertIn("pe.file_offset(va, 4)", audit)
        self.assertIn("pe.read_va(start, end - start)", audit)
        self.assertIn("EXPECTED_PDATA_FUNCTIONS = 31053", audit)
        self.assertIn("STATIC_SECTION_CORRECT_CANDIDATE_DISASSEMBLY", audit)
        self.assertIn('"semantic_role": "UNASSIGNED"', audit)
        self.assertIn('"havok_worker_runtime_integrated": False', audit)
        self.assertNotIn("va - IMAGE_BASE", audit)
        self.assertNotIn("va_slice(image", audit)

        self.assertIn("PointerToRawData", tests)
        self.assertIn("test_ppc_window_disassembly_uses_raw_file_bytes_and_owner_joins", tests)
        self.assertIn("test_candidate_data_words_are_read_from_raw_section_pointer", tests)
        self.assertIn("python ci/test_audit_usa_havok_worker_dispatch.py", workflow)
        self.assertIn("audit_usa_havok_worker_dispatch.py --pe-file-image $mapped", workflow)
        self.assertIn("$havokName", workflow)
        self.assertIn("CP335/CP336/CP340 Havok worker/context/task PPC evidence", workflow)
        self.assertIn("$havokUpload", workflow)

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_havok_worker_audit_uses_corrected_pe_bytes_and_stays_candidate_only(self):
        audit = (ROOT / "ci" / "audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        tests = (ROOT / "ci" / "test_audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")

        self.assertIn("pe.file_offset(va, 4)", audit)
        self.assertIn("pe.read_va(start, end - start)", audit)
        self.assertIn("EXPECTED_PDATA_FUNCTIONS = 31053", audit)
        self.assertIn("STATIC_SECTION_CORRECT_CANDIDATE_DISASSEMBLY", audit)
        self.assertIn('"semantic_role": "UNASSIGNED"', audit)
        self.assertIn('"havok_worker_runtime_integrated": False', audit)
        self.assertNotIn("va - IMAGE_BASE", audit)
        self.assertNotIn("va_slice(image", audit)

        self.assertIn("PointerToRawData", tests)
        self.assertIn("test_ppc_window_disassembly_uses_raw_file_bytes_and_owner_joins", tests)
        self.assertIn("test_candidate_data_words_are_read_from_raw_section_pointer", tests)
        self.assertIn("python ci/test_audit_usa_havok_worker_dispatch.py", workflow)
        self.assertIn("audit_usa_havok_worker_dispatch.py --pe-file-image $mapped", workflow)
        self.assertIn("$havokName", workflow)
        self.assertIn("CP335/CP336/CP340 Havok worker/context/task PPC evidence", workflow)
        self.assertIn("$havokUpload", workflow)

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
", direct_builder)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_pc2008_bridge_has_its_own_manual_workflow(self):
        bridge_path = ROOT / ".github" / "workflows" / "hulk-pc2008-bridge.yml"
        workflow = bridge_path.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", workflow)
        self.assertIn("pc2008_toolchain:", workflow)
        self.assertIn("pc2008_sm3_bank_check:", workflow)
        self.assertIn("pc2008_mod/Build-PC-ASI.ps1", workflow)
        self.assertIn("HulkPC-ASI-x86-candidate-", workflow)
        self.assertIn("actions/upload-artifact@v4", workflow)
        self.assertNotIn("native_port/", workflow)
        self.assertNotIn("default.xex", workflow.casefold())
        self.assertNotIn("XEXRecomp", workflow)


if __name__ == "__main__":
    unittest.main(verbosity=2)
