#!/usr/bin/env python3
"""Protect the unified NativePC Windows build and isolated original-PC bridge."""
from pathlib import Path
import re
import tempfile
import hashlib
import json
import unittest
import zipfile

from package_cp382_383_audit import (
    PE_FILE_IMAGE_SHA256,
    TOOL_ARCHIVE_SHA256,
    ReportError,
    package_reports,
)
from verify_cp382_383_tool_archive import (
    EXPECTED_FILES,
    EXPECTED_FORMAT,
    EXPECTED_REVISION,
    BundleError,
    verify_archive,
)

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

    def test_xex_basefile_guest_va_and_import_audit_keep_roles_unassigned(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        audit = (ROOT / "ci" / "audit_usa_xex_basefile.py").read_text(encoding="utf-8")
        tests = (ROOT / "ci" / "test_audit_usa_xex_basefile.py").read_text(encoding="utf-8")
        havok = (ROOT / "ci" / "audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        generator = (ROOT / "ci" / "generate_usa_native_class_catalog.py").read_text(encoding="utf-8")

        self.assertIn("def guest_offset(", audit)
        self.assertIn("offset = va - base", audit)
        self.assertIn("raw_mismatch = raw_word != source_word", audit)
        self.assertIn("if raw_mismatches != EXPECTED_IMPORTS:", audit)
        self.assertIn('"base_relative_descriptors_valid": True', audit)
        self.assertIn('"pe_raw_pointer_mismatches": raw_mismatches', audit)
        self.assertIn('"status": "VERIFIED_XEX_BASEFILE_GUEST_ADDRESSING"', audit)
        self.assertIn('"address_model_admission": True', audit)
        self.assertIn('"authority": "CP401"', audit)
        self.assertIn('"production_admission": False', audit)
        self.assertIn("test_guest_va_maps_to_basefile_offset_not_pe_raw_pointer", tests)
        self.assertIn("XEXBasefileImage", generator)
        self.assertIn("self.image.read_va(va, size)", generator)
        self.assertIn("basefile[guest_VA - LoadAddress]", generator)
        self.assertNotIn("section_file_offset(", generator)
        self.assertNotIn("raw_pointer +", generator)
        self.assertIn('"candidate_semantic_roles_assigned": False', havok)
        self.assertIn("pe_raw_pointer_mismatches -ne 637", workflow)
        self.assertIn("semantic roles assigned=0; runtime integrated=false", workflow)
        self.assertNotIn("audit_usa_segment_manager_targets.py --mapped-image $mapped", workflow)

    def test_xex_basefile_audit_reuses_the_single_pinned_sha256(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        audit_check = "$baseAudit.source.usa_xex_sha256 -cne $env:HULK_PINNED_XEX_SHA256.ToLowerInvariant() -or"
        audit_lines = [
            line.strip()
            for line in workflow.splitlines()
            if "$baseAudit.source.usa_xex_sha256 -cne" in line
        ]
        self.assertEqual(audit_lines, [audit_check])
        self.assertIn("HULK_PINNED_XEX_SHA256: '346A73690303F6633BFDAF9850E78793FE07CDBFB8F849B89FBEE320630B11F0'", workflow)

    def test_canonical_source_preflight_entrypoint_runs_on_windows_host(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        self.assertIn("      - name: Run canonical Python NativePC source preflight", workflow)
        self.assertIn("python ci/run_hulk_source_preflight.py", workflow)

    def test_main_pushes_run_only_zero_xbox_host_validation(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        header, jobs = workflow.split("\njobs:\n", 1)
        self.assertIn("push:", header)
        self.assertIn("branches: [main]", header)
        self.assertIn("'ci/**'", header)
        self.assertIn("'native_port/**'", header)
        self.assertIn("workflow_dispatch:", header)
        self.assertIn("default: native_host", header)
        self.assertNotIn("native_recomp_candidate", header)
        self.assertNotIn("pull_request:", workflow)
        job_ids = re.findall(r"^  ([a-z_0-9]+):\s*$", jobs, re.M)
        self.assertEqual(job_ids, ["native_host", "native_recomp_candidate"])

        host = jobs.split("  native_host:", 1)[1].split(
            "  native_recomp_candidate:", 1
        )[0]
        candidate = jobs.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("github.event_name == 'push'", host)
        self.assertIn("github.event_name == 'workflow_dispatch'", host)
        self.assertIn("inputs.target == 'native_host'", host)
        self.assertIn("-DHULK_NATIVE_CORE_ONLY=ON", host)
        self.assertIn("eor_havok_native_object_sidecars_test", host)
        self.assertIn("eor_havok_dataset_entry_test", host)
        self.assertIn("eor_havok_packfile_test", host)
        self.assertIn("eor_native_havok_solver_export_test", host)
        self.assertIn("eor_havok_(packfile|dataset_entry|native_object_sidecars)_test", host)

        # The host-only job may consume the authenticated USA XEX transiently
        # to regenerate metadata-only class registrations. It must delete both
        # input images before any host build/package stage; the resulting
        # zero-Xbox runtime/package must not contain either input.
        catalog_start = host.index("      - name: Generate USA class registry from authenticated XEX basefile")
        catalog_end = host.index("      - name: Configure isolated Win32 Vulkan", catalog_start)
        catalog_step = host[catalog_start:catalog_end]
        host_without_catalog_input = host[:catalog_start] + host[catalog_end:]
        self.assertIn("default.xex", catalog_step)
        self.assertIn("restore_usa_mapped_image.py", catalog_step)
        self.assertIn("generate_usa_native_class_catalog.py", catalog_step)
        self.assertIn("--xex-basefile $basefile", catalog_step)
        self.assertIn("Remove-Item -LiteralPath $basefile -Force", catalog_step)
        self.assertIn("audit_usa_xex_basefile.py", catalog_step)
        self.assertIn("audit_usa_havok_worker_dispatch.py", catalog_step)
        self.assertNotIn("audit_usa_owner_registry_pe_file_image_382.py", catalog_step)
        self.assertNotIn("audit_usa_owner_registry_ppc32be_disassembly_383.py", catalog_step)
        self.assertIn("Remove-Item -LiteralPath $xex -Force", catalog_step)
        self.assertIn("callbacks remain opaque PPC tokens", catalog_step)
        self.assertNotIn("default.xex", host_without_catalog_input)
        self.assertNotIn("AllowTransitionalXexGuest", host)

        # The transitional guest candidate is explicit QA only. It cannot
        # masquerade as the Zero-Xbox host or a NativePC release.
        self.assertIn("Transitional XEXRecomp QA candidate (not a NativePC release)", candidate)
        self.assertIn("github.event_name == 'workflow_dispatch'", candidate)
        self.assertIn("inputs.target == 'xexrecomp_qa_candidate'", candidate)
        self.assertIn("github.event_name == 'push'", candidate)
        self.assertIn("[run-xexrecomp-qa]", candidate)
        self.assertNotIn("zero_xbox_compatible\\\":true", candidate)
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", candidate)
        self.assertIn("DiligentGraphics/DiligentCore", candidate)
        self.assertIn("HULK_PINNED_XEX_SHA256", candidate)
        self.assertNotIn("'-BuildOnly'", candidate)
        self.assertIn("package_xexrecomp_qa.py --verify-archive $output", candidate)
        self.assertIn("verified manual-test package=", candidate)
        self.assertIn("gameplay/first-Present not certified", candidate)
        self.assertIn("Upload XEXRecomp QA build for manual launch testing", candidate)
        self.assertIn("actions/upload-artifact@v4", candidate)
        self.assertIn("Hulk-XEXRecomp-USA-QA-${{ github.run_id }}.zip", candidate)
        self.assertIn("if-no-files-found: error", candidate)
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
        self.assertIn("NATIVE-COMPILE-FAILURE-MATCH", workflow)
        self.assertIn("NATIVE-COMPILE-TAIL", workflow)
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

    def test_cp401_basefile_address_model_supersedes_cp398_cp399_raw_pe_view(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        audit = (ROOT / "ci" / "audit_usa_xex_basefile.py").read_text(encoding="utf-8")
        self.assertIn("Run authenticated USA XEX basefile and Havok candidate audits", workflow)
        self.assertIn("python ci/audit_usa_xex_basefile.py --xex $xex --basefile $basefile --json-out $basefileReport", workflow)
        self.assertIn("python ci/audit_usa_havok_worker_dispatch.py --xex-basefile $basefile --json-out $havokReport", workflow)
        self.assertIn('"status": "VERIFIED_XEX_BASEFILE_GUEST_ADDRESSING"', audit)
        self.assertIn('"address_model_admission": True', audit)
        self.assertIn("checkpoint = 'CP401'", workflow)
        self.assertIn("address_model_authority = 'CP401'", workflow)
        self.assertIn("guest_address_rule = 'decompressed_xex_basefile[guest_VA - LoadAddress]'", workflow)
        self.assertIn("supersedes = @('CP398','CP399')", workflow)
        self.assertNotIn("requires_reconciliation_with_cp399", workflow)
        self.assertNotIn("PE_file_image[PointerToRawData + (guest_VA - ImageBase - Section.VirtualAddress)]", workflow)
        self.assertIn("source_semantics_admitted = $false", workflow)
        self.assertIn("game_launch_and_first_present_verified = $false", workflow)

    def test_candidate_stages_pinned_private_eor_and_pc_ui_inputs_before_build(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        stage = workflow.index("Stage authenticated private EoR banks and PC UI bank")
        build = workflow.index("Build NativePC EXE with temporary XEXRecomp and existing EoR Vulkan host")
        self.assertLess(stage, build)
        self.assertIn("gh release download hulk-ci-input-on-publish --repo AD010/hulk-cloud --pattern 'Hulk-EoR-Offline-USA.zip'", workflow)
        self.assertIn("python ci/stage_hulk_private_eor_pack.py --check-pack $eorPack", workflow)
        self.assertIn("private_ui/HEORPCU1.xz.b64", workflow)
        self.assertIn("e7722b694d6d0e47aadfa1164c4a3568e07bc96e", workflow)
        self.assertIn("Accept: application/vnd.github.raw", workflow)
        self.assertIn("python ci/stage_hulk_private_eor_pack.py --decode-pc-ui $pcUiEncoded --output-pc-ui $pcUi", workflow)
        self.assertIn("Six EoR banks and the 24-texture PC UI bank are authenticated and staged.", workflow)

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
        self.assertIn("WINVER=0x0A00 _WIN32_WINNT=0x0A00", host)
        self.assertIn("Diligent-Common user32", host)
        self.assertIn("target_link_libraries(eor_native_pc_win32_window_test PRIVATE", cmake)
        self.assertIn("eor_native_pc_win32_window_test", workflow)
        self.assertIn("pc_win32_window_test", workflow)
        self.assertIn("'eor_native_pc_win32_window_test'", direct_builder)
        self.assertIn("eor_native_pc_win32_window_test", direct_builder)
        self.assertIn("^eor_native_pc_win32_window_test$", direct_builder)
        self.assertIn("SetForegroundWindow(hwnd)", window_test)
        self.assertIn("GetForegroundWindow()!=hwnd", window_cpp)
        self.assertIn("LoadCursorW(nullptr,MAKEINTRESOURCEW(32512))", window_cpp)
        self.assertNotIn("LoadCursorW(nullptr,IDC_ARROW)", window_cpp)

        for symbol in (
            "CreateWindowExW",
            "DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2",
            "AdjustWindowRectExForDpi",
            "WM_DPICHANGED",
            "RegisterRawInputDevices",
            "RIM_TYPEKEYBOARD",
            "RI_KEY_E0",
            "RI_KEY_E1",
            "scan_codes",
            "WM_INPUT",
            "WM_KEYDOWN",
            "WM_MOUSEMOVE",
            "WM_MOUSEWHEEL",
            "WM_GETMINMAXINFO",
            "SetMouseCapture",
            "SetFullscreen",
            "WM_NCDESTROY",
        ):
            with self.subTest(symbol=symbol):
                self.assertIn(symbol, window_cpp)

        self.assertIn("std::uint32_t client_width=0", window_h)
        self.assertIn("std::uint32_t dpi=96", window_h)
        self.assertIn("1366,768", window_test)
        self.assertIn("borderless fullscreen enter", window_test)
        self.assertIn("minimum physical client size", window_test)
        self.assertIn("explicit raw mouse capture", window_test)
        self.assertNotIn("SDL_", window_cpp)
        self.assertNotIn("REX", window_cpp)
        self.assertNotIn("xam", window_cpp.casefold())

    def test_havok_worker_audit_uses_xex_basefile_guest_addresses_and_stays_candidate_only(self):
        audit = (ROOT / "ci" / "audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        basefile_audit = (ROOT / "ci" / "audit_usa_xex_basefile.py").read_text(encoding="utf-8")
        tests = (ROOT / "ci" / "test_audit_usa_havok_worker_dispatch.py").read_text(encoding="utf-8")
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        reader = (ROOT / "ci" / "hulk_xex_basefile_image.py").read_text(encoding="utf-8")

        self.assertIn("from hulk_xex_basefile_image import XEXBasefileImage, XEXBasefileError", audit)
        self.assertIn("pe.read_va(pe.image_base + section.virtual_address, extent)", audit)
        self.assertIn("EXPECTED_PDATA_FUNCTIONS = 31053", audit)
        self.assertIn("STATIC_XEX_BASEFILE_CANDIDATE_DISASSEMBLY", audit)
        self.assertIn('"semantic_role": "UNASSIGNED"', audit)
        self.assertIn('"havok_worker_runtime_integrated": False', audit)
        self.assertIn('"candidate_semantic_roles_assigned": False', audit)
        self.assertIn('"guest_addressing": "decompressed_xex_basefile[VA-LoadAddress]"', audit)
        self.assertIn("JOB_POP_CALLBACK = 0x8253D868", basefile_audit)
        self.assertIn("JOB_POP_TABLE = 0x8253D8D8", basefile_audit)
        self.assertIn("FINISH_JOB_CALLBACK = 0x8253DF88", basefile_audit)
        self.assertIn("FINISH_JOB_TABLE = 0x8253DFDC", basefile_audit)
        self.assertIn("queue_callback_audit(basefile, base, pdata_rows)", basefile_audit)
        self.assertIn("instruction_anchors", basefile_audit)
        self.assertIn("cpu_job_execution_dispatch_identified", basefile_audit)
        self.assertIn("$baseAudit.queue_callbacks.registered_callbacks.job_pop.helper_dispatch_table.entry_count -ne 15", workflow)
        self.assertIn("$baseAudit.queue_callbacks.registered_callbacks.finish_job.helper_dispatch_table.entry_count -ne 13", workflow)
        self.assertIn("$baseAudit.queue_callbacks.instruction_anchors.Count -ne 24", workflow)
        self.assertIn("rva = va - self.image_base", reader)
        self.assertIn("test_pdata_and_worker_lead_use_xex_guest_basefile_offsets", tests)
        self.assertIn("test_candidate_code_windows_are_redissected_from_xex_guest_bytes", tests)
        self.assertIn("self.raw[TEXT_RVA:TEXT_RVA + 0x40]", tests)
        self.assertIn("python ci/test_audit_usa_havok_worker_dispatch.py", workflow)
        self.assertIn("$havokWorker.status -ne 'STATIC_XEX_BASEFILE_CANDIDATE_DISASSEMBLY'", workflow)
        self.assertIn("$havokWorker.candidate_count -ne 37", workflow)
        self.assertIn("$havokDataWindows.Count -ne 5", workflow)
        self.assertIn("$havokCodeWindows.Count -ne 2", workflow)
        self.assertIn("$havokDirectTargets.Count -ne 8", workflow)
        self.assertIn("semantic roles assigned=0; runtime integrated=false", workflow)
        self.assertNotIn("audit_usa_havok_worker_dispatch.py --pe-file-image $mapped", workflow)

    def test_spirv_cross_exceptions_are_enabled_only_on_the_two_required_targets(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        start = cmake.index("function(hulk_configure_diligent_cpu_isa)")
        end = cmake.index("endfunction()", start)
        policy = cmake[start:end]

        self.assertIn("if(NOT TARGET spirv-cross-core)", policy)
        self.assertIn("target_compile_options(spirv-cross-core PRIVATE /EHsc)", policy)
        self.assertIn("get_target_property(_hulk_spirv_core_exception_options", policy)
        self.assertIn("if(TARGET spirv-cross-glsl)", policy)
        self.assertIn("target_compile_options(spirv-cross-glsl PRIVATE /EHsc)", policy)
        self.assertIn("get_target_property(_hulk_spirv_glsl_exception_options", policy)
        self.assertIn("message(STATUS \"SPIRV-Cross clang-cl targets: /EHsc enabled (target-scoped)\")", policy)
        self.assertIn("if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES \"Clang\")", policy)
        self.assertNotIn("SPIRV-Tools-static PRIVATE /EHsc", policy)
        self.assertNotIn("SPIRV-Tools-opt PRIVATE /EHsc", policy)
        self.assertNotIn("incredible_hulk PRIVATE /EHsc", policy)
        self.assertNotIn("add_compile_options(/EHsc)", cmake)
        self.assertNotIn("set(CMAKE_CXX_FLAGS /EHsc", cmake)

    def test_nativepc_session_builds_every_ctest_executable_before_running_ctest(self):
        builder = (ROOT / "ci" / "build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        cmake = CMAKE_PATH.read_text(encoding="utf-8")

        build_start = builder.index("$nativePcTargets = @(")
        build_end = builder.index("\n    )", build_start)
        built_targets = set(re.findall(r"'([^']+)'", builder[build_start:build_end]))

        ctest_match = re.search(
            r"'-R','\^\(([^']+)\)\$'",
            builder,
        )
        self.assertIsNotNone(ctest_match, "NativePC session CTest filter is missing")
        tested_targets = set(ctest_match.group(1).split("|"))
        self.assertTrue(tested_targets, "NativePC session CTest filter is empty")
        self.assertLessEqual(
            tested_targets,
            built_targets,
            "NativePC session runs CTest targets without explicitly building them: "
            + ", ".join(sorted(tested_targets - built_targets)),
        )

        # This test is EXCLUDE_FROM_ALL in the host-only CMake graph, so it
        # must remain an explicit session build dependency before CTest.
        self.assertIn("eor_bruce_breakable_quickdata_test", built_targets)
        self.assertIn("eor_bruce_breakable_quickdata_test)", cmake)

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

    def test_private_usa_aot_package_is_authenticated_then_loaded_by_the_production_cpp_package(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        verifier = (ROOT / "ci" / "verify_private_eor_offline_package.py").read_text(encoding="utf-8")
        verifier_tests = (ROOT / "ci" / "test_private_eor_offline_package.py").read_text(encoding="utf-8")
        cpp_test = (ROOT / "ci" / "eor_native_pc_aot_shader_bank_test.cpp").read_text(encoding="utf-8")
        package_cpp = (ROOT / "native_port" / "src" / "eor_native_pc_aot_shader_package.cpp").read_text(encoding="utf-8")

        start = workflow.index("      - name: Generate USA class registry from authenticated XEX basefile")
        end = workflow.index("      - name: Configure isolated Win32 Vulkan", start)
        source_step = workflow[start:end]
        self.assertIn("Hulk-EoR-Offline-USA.zip", source_step)
        self.assertIn("95dc6cf2b27443e765e71943d282b9cf31f7b106d2ce0d7648735b29dd8e51c7", verifier)
        self.assertIn("python ci/verify_private_eor_offline_package.py", source_step)
        self.assertIn("HULK_NATIVE_AOT_PACKAGE_DIR=", source_step)
        self.assertIn("eor_offline", source_step)
        self.assertIn("test_private_eor_offline_package.py", workflow)
        self.assertIn("EXPECTED_MEMBERS", verifier)
        self.assertIn("archive.testzip()", verifier)
        self.assertIn("os.replace(stage, destination)", verifier)
        self.assertIn("test_rejects_archive_digest_drift_before_creating_destination", verifier_tests)
        self.assertIn("test_rejects_extra_member_and_member_digest_drift", verifier_tests)

        build = workflow.index("cmake --build B:")
        build_end = workflow.index("      - name: Run NativePC host and CPU regression suite", build)
        build_step = workflow[build:build_end]
        self.assertIn("eor_native_pc_aot_shader_bank_test", build_step)
        ctest_start = build_end
        ctest_end = workflow.index("      - name: Package zero-Xbox host outputs as a private validation ZIP", ctest_start)
        ctest_step = workflow[ctest_start:ctest_end]
        self.assertIn("$env:HULK_NATIVE_AOT_PACKAGE_DIR", ctest_step)
        self.assertIn("eor_native_(havok_.*_test|pc_.*_test", ctest_step)

        self.assertIn("HULK_NATIVE_AOT_PACKAGE_DIR", cpp_test)
        self.assertIn("NativePcAotShaderPackage package(", cpp_test)
        expected = (
            "package.ShaderCount()==5194u",
            "package.VertexShaderCount()==2597u",
            "package.PixelShaderCount()==2597u",
            "package.EffectCount()==231u",
            "package.EffectPassCandidateCount()==2597u",
            "package.ReflectionShaderCount()==5194u",
            "package.OriginalSamplerShaderCount()==5194u",
        )
        for assertion in expected:
            self.assertIn(assertion, cpp_test)
        self.assertIn("checked_effect_passes==2597u", cpp_test)
        self.assertIn("package.HasEffectPassCandidate(effect_hash,pass_index,vertex,pixel)", cpp_test)
        self.assertIn("package.FindOriginalReflection(vertex,Stage::Vertex)", cpp_test)
        self.assertIn("package.FindOriginalXdkSamplerDeclarations(pixel,Stage::Pixel)", cpp_test)
        self.assertIn("validated_pairs!=2597u", package_cpp)

    def test_cp382_383_pe_file_tools_are_archival_not_xex_basefile_runtime_inputs(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        start = workflow.index("      - name: Generate USA class registry from authenticated XEX basefile")
        end = workflow.index("      - name: Configure isolated Win32 Vulkan", start)
        catalog = workflow[start:end]
        verifier = (ROOT / "ci" / "verify_cp382_383_tool_archive.py").read_text(encoding="utf-8")
        packager = (ROOT / "ci" / "package_cp382_383_audit.py").read_text(encoding="utf-8")

        self.assertNotIn("hulk-cp382-383-tools-d9c2c2ef3b5f.zip", catalog)
        self.assertNotIn("audit_usa_owner_registry_pe_file_image_382.py", catalog)
        self.assertNotIn("audit_usa_owner_registry_ppc32be_disassembly_383.py", catalog)
        self.assertNotIn("package_cp382_383_audit.py", catalog)
        self.assertNotIn("Publish corrected CP382/383 evidence privately", workflow)
        self.assertNotIn("HULK_CP382_AUDIT_ZIP_SHA256", workflow)
        self.assertIn("EXPECTED_FILES", verifier)
        self.assertIn("manifest.json", verifier)
        self.assertIn("CORRECTED_SOURCE_WINDOWS_ONLY", packager)
        self.assertIn("STATIC_DISASSEMBLY_ONLY", packager)
        self.assertIn("UNASSIGNED_REVALIDATION_CANDIDATE", packager)
        self.assertIn("UNASSIGNED_STATIC_DISASSEMBLY_ONLY", packager)
        self.assertIn("CP401", catalog)
        self.assertIn("pe_raw_pointer_mismatches -ne 637", catalog)


    def test_cp382_private_tool_bundle_verifier_checks_manifest_and_members(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path = root / "tools.zip"
            output_dir = root / "extracted"
            payloads = {name: (name + "\\n").encode("utf-8") for name in EXPECTED_FILES}
            manifest = {
                "format": EXPECTED_FORMAT,
                "revision": EXPECTED_REVISION,
                "files": [
                    {"name": name, "sha256": hashlib.sha256(payloads[name]).hexdigest()}
                    for name in sorted(EXPECTED_FILES)
                ],
            }
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("manifest.json", json.dumps(manifest).encode("utf-8"))
                for name in sorted(payloads):
                    archive.writestr(name, payloads[name])

            digest = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            verified = verify_archive(archive_path, output_dir, digest)
            self.assertEqual(verified["revision"], EXPECTED_REVISION)
            self.assertEqual({path.name for path in output_dir.iterdir()}, EXPECTED_FILES)
            for name, expected in payloads.items():
                self.assertEqual((output_dir / name).read_bytes(), expected)
            with self.assertRaises(BundleError):
                verify_archive(archive_path, root / "wrong-pin", "0" * 64)

    def test_cp382_audit_packager_validates_static_contract_and_round_trips(self):
        cp382 = {
            "status": "CORRECTED_SOURCE_WINDOWS_ONLY",
            "source": {
                "pe_file_image_sha256": PE_FILE_IMAGE_SHA256,
                "source_layout": "decrypted_pe_file_image_pointer_to_raw_data",
                "text": {"rva": "0x1B2000", "raw_pointer": "0x1A6600"},
                "pdata": {"function_count": 31053},
            },
            "counts": {"source_leads": 31},
            "candidates": [
                {"semantic_status": "UNASSIGNED_REVALIDATION_CANDIDATE"}
                for _ in range(31)
            ],
        }
        cp383 = {
            "status": "STATIC_DISASSEMBLY_ONLY",
            "source": {
                "pe_file_image_sha256": PE_FILE_IMAGE_SHA256,
                "source_layout": "decrypted_pe_file_image_pointer_to_raw_data",
                "text": {"rva": "0x1B2000", "raw_pointer": "0x1A6600"},
                "pdata": {"function_count": 31053},
            },
            "decoder": {"version": "5.0.9"},
            "counts": {
                "source_candidate_leads": 31,
                "disassembled_instructions": 173,
            },
            "windows": [
                {"semantic_status": "UNASSIGNED_STATIC_DISASSEMBLY_ONLY"}
            ],
        }
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            cp382_path = root / "cp382.json"
            cp383_path = root / "cp383.json"
            output_path = root / "audit.zip"
            cp382_path.write_text(json.dumps(cp382), encoding="utf-8")
            cp383_path.write_text(json.dumps(cp383), encoding="utf-8")
            digest = package_reports(
                cp382_path, cp383_path, output_path,
                "a" * 40, "12345", TOOL_ARCHIVE_SHA256,
            )
            self.assertEqual(len(digest), 64)
            with zipfile.ZipFile(output_path) as archive:
                self.assertIsNone(archive.testzip())
                self.assertEqual(
                    set(archive.namelist()),
                    {"usa-owner-registry-cp382.json", "usa-owner-registry-cp383.json", "manifest.json"},
                )
                manifest_raw = archive.read("manifest.json")
                self.assertTrue(manifest_raw.endswith(bytes([10])))
                manifest = json.loads(manifest_raw)
                self.assertEqual(manifest["format"], "hulk-cp382-cp383-audit-v1")
                self.assertEqual(manifest["tool_archive_sha256"], TOOL_ARCHIVE_SHA256)
                self.assertEqual(manifest["pe_file_image_sha256"], PE_FILE_IMAGE_SHA256)
                self.assertEqual(len(manifest["reports"]), 2)
            cp382["candidates"][0]["semantic_status"] = "ASSIGNED"
            cp382_path.write_text(json.dumps(cp382), encoding="utf-8")
            with self.assertRaises(ReportError):
                package_reports(
                    cp382_path, cp383_path, root / "invalid.zip",
                    "a" * 40, "12345", TOOL_ARCHIVE_SHA256,
                )



if __name__ == "__main__":
    unittest.main(verbosity=2)
