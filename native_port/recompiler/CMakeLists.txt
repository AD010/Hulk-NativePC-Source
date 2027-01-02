cmake_minimum_required(VERSION 3.25)
project(incredible_hulk LANGUAGES C CXX)
if(WIN32)
    enable_language(RC)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32 OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR
   NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    message(FATAL_ERROR
        "Use the Windows clang-cl frontend with the MSVC STL and Windows SDK; GNU-driver clang++ is not supported.")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Never label or package a guest/XDK build as NativePC. The strict gate is
# independently tested before any legacy SDK/toolchain downloads occur.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_zero_xbox_gate.py"
    RESULT_VARIABLE zero_xbox_gate_test_status)
if(NOT zero_xbox_gate_test_status EQUAL 0)
    message(FATAL_ERROR "Zero-Xbox acceptance gate regression failed")
endif()
set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)
option(HULK_XEX_BUILD_CERTIFIED "Build a fully certified direct XEX runtime only after all ABI/gameplay gates pass" OFF)
option(HULK_XEX_BUILD_RUNTIME "Build the standalone direct XEXRecomp NativePC runtime" OFF)
if(HULK_XEX_BUILD_CERTIFIED AND HULK_XEX_BUILD_RUNTIME)
    message(FATAL_ERROR "Certified and runtime-candidate build modes are mutually exclusive")
endif()
include(FetchContent)
# Same runtime and three backends as upstream, without rexglue_setup_target.
FetchContent_Declare(hulk_xex_sdk
    GIT_REPOSITORY https://github.com/TGP482/Xbox360XEXRecomp.git
    GIT_TAG ${HULK_XEX_SDK_REV})
FetchContent_GetProperties(hulk_xex_sdk)
if(NOT hulk_xex_sdk_POPULATED)
    FetchContent_Populate(hulk_xex_sdk)
endif()
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${hulk_xex_sdk_SOURCE_DIR}"
    RESULT_VARIABLE sdk_status OUTPUT_VARIABLE actual_sdk OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT sdk_status EQUAL 0 OR NOT actual_sdk STREQUAL HULK_XEX_SDK_REV)
    message(FATAL_ERROR "XEX SDK revision mismatch")
endif()
set(SDK "${hulk_xex_sdk_SOURCE_DIR}")
# Keep the XEX decompressed basefile in the console's base-relative guest
# address layout. Preserve source import descriptor words before runtime
# import binding; do not apply Windows PE PointerToRawData remapping.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xex_image_section_mapping.py"
    RESULT_VARIABLE xex_image_map_fixture_status)
if(NOT xex_image_map_fixture_status EQUAL 0)
    message(FATAL_ERROR "XEX basefile/import-source fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_xex_image_section_mapping.py" "${SDK}"
    RESULT_VARIABLE xex_image_map_patch_status)
if(NOT xex_image_map_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX basefile/import-source patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xex_image_section_mapping.py" "${SDK}"
    RESULT_VARIABLE xex_image_map_sdk_status)
if(NOT xex_image_map_sdk_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX basefile/import-source integration regression failed")
endif()
file(MAKE_DIRECTORY "${SDK}/xdk/6534")
foreach(name layout signatures)
    configure_file("profile/6534/${name}.toml" "${SDK}/xdk/6534/${name}.toml" COPYONLY)
endforeach()
# Pass the authenticated retail XEX unchanged. Its Basic-compressed basefile
# is already laid out in guest memory at LoadAddress with sections at their
# RVAs; retain that layout and never apply a second PointerToRawData remap.
# Do not pre-map or inject a second copy into the fetched SDK dependency.
configure_file("src/sdk/hulk_6534_predication.h"
    "${SDK}/runtime/xdk/hulk_6534_predication.h" COPYONLY)
configure_file("src/sdk/hulk_6534_indexed_up.h"
    "${SDK}/runtime/xdk/hulk_6534_indexed_up.h" COPYONLY)
configure_file("src/sdk/hulk_6534_event.h"
    "${SDK}/runtime/xdk/hulk_6534_event.h" COPYONLY)
configure_file("../src/xex_guest_runtime_api.h"
    "${SDK}/runtime/xdk/xex_guest_runtime_api.h" COPYONLY)
configure_file("src/sdk/hulk_eor_host_services.h"
    "${SDK}/runtime/xdk/hulk_eor_host_services.h" COPYONLY)
configure_file("src/sdk/hulk_eor_guest_bridge.h"
    "${SDK}/runtime/xdk/hulk_eor_guest_bridge.h" COPYONLY)
configure_file("src/sdk/hulk_eor_guest_bridge.cpp"
    "${SDK}/runtime/xdk/hulk_eor_guest_bridge.cpp" COPYONLY)
configure_file("src/sdk/hulk_usa_missing_imports.cpp"
    "${SDK}/runtime/xam/hulk_usa_missing_imports.cpp" COPYONLY)
# This host bridge uses try/catch to keep callback lifetime and shutdown failures
# contained. Keep exception support local to this translation unit; generated PPC
# code remains built with the upstream runtime flags.
if(MSVC)
    set_source_files_properties("${SDK}/runtime/xdk/hulk_eor_guest_bridge.cpp"
        PROPERTIES COMPILE_OPTIONS "/EHsc")
else()
    set_source_files_properties("${SDK}/runtime/xdk/hulk_eor_guest_bridge.cpp"
        PROPERTIES COMPILE_OPTIONS "-fexceptions")
endif()
# Reuse the same verified USA watchdog as the active EoR port.
configure_file("../src/eor_native_gpu_watchdog.h"
    "${SDK}/runtime/xdk/eor_native_gpu_watchdog.h" COPYONLY)
configure_file("../src/eor_engine_index_allocation.h"
    "${SDK}/runtime/xdk/eor_engine_index_allocation.h" COPYONLY)
configure_file("src/sdk/hulk_6534_query_samples.h"
    "${SDK}/runtime/gpu/hulk_6534_query_samples.h" COPYONLY)
configure_file("src/sdk/hulk_6534_fence_delivery.h"
    "${SDK}/runtime/gpu/hulk_6534_fence_delivery.h" COPYONLY)
# Restore the USA XCONFIG_USER_VIDEO_FLAGS contract before guest startup.
# The upstream fallback zeroes unknown settings, but Xenia's implementation
# identifies category 3 / setting 10 as a four-byte 0x00040000 value.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_hulk_xconfig.py"
    RESULT_VARIABLE hulk_xconfig_fixture_status)
if(NOT hulk_xconfig_fixture_status EQUAL 0)
    message(FATAL_ERROR "USA XConfig video-flags fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_hulk_xconfig.py" "${SDK}"
    RESULT_VARIABLE hulk_xconfig_patch_status)
if(NOT hulk_xconfig_patch_status EQUAL 0)
    message(FATAL_ERROR "USA XConfig video-flags SDK backport rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_hulk_xconfig.py" "${SDK}"
    RESULT_VARIABLE hulk_xconfig_sdk_test_status)
if(NOT hulk_xconfig_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "USA XConfig video-flags SDK integration regression failed")
endif()
# Reproduce the XEX kernel contract: XexCheckExecutablePrivilege(n) reads
# bit n from the loaded image's XEX_HEADER_SYSTEM_FLAGS optional header.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_hulk_privilege.py"
    RESULT_VARIABLE hulk_privilege_fixture_status)
if(NOT hulk_privilege_fixture_status EQUAL 0)
    message(FATAL_ERROR "XEX system-flag privilege fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_hulk_privilege.py" "${SDK}"
    RESULT_VARIABLE hulk_privilege_patch_status)
if(NOT hulk_privilege_patch_status EQUAL 0)
    message(FATAL_ERROR "XEX system-flag privilege SDK patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_hulk_privilege.py" "${SDK}"
    RESULT_VARIABLE hulk_privilege_sdk_test_status)
if(NOT hulk_privilege_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "XEX system-flag privilege SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_6534.py" "${SDK}"
    RESULT_VARIABLE sdk_patch_status)
if(NOT sdk_patch_status EQUAL 0)
    message(FATAL_ERROR "Hulk XDK 6534 source patch rejected")
endif()
# The pinned VMX implementation used SSSE3/SSE4.1 builtins even though the
# direct Windows candidate deliberately promises only the x86-64/SSE2 floor.
# Rewrite the exact pinned upstream header to scalar-equivalent operations;
# the patch rejects any SDK source that is not the reviewed immutable blob.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_vm_intrinsics.py" "${SDK}"
    RESULT_VARIABLE vmx_compat_patch_status)
if(NOT vmx_compat_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEXRecomp VMX x86-64/SSE2 compatibility patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_vm_intrinsics.py" "${SDK}"
    RESULT_VARIABLE vmx_compat_test_status)
if(NOT vmx_compat_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEXRecomp VMX compatibility regression failed")
endif()
# Map the Windows host's digital desktop output to a supported USA XAVPACK.
# The original USA startup explicitly rejects AVPACK=1; the SDK default was
# incorrectly set to 1 and caused the title to call XamLoaderTerminateTitle.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nativepc_avpack.py"
    RESULT_VARIABLE nativepc_avpack_fixture_test_status)
if(NOT nativepc_avpack_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "NativePC XGetAVPack fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_nativepc_avpack.py" "${SDK}"
    RESULT_VARIABLE nativepc_avpack_patch_status)
if(NOT nativepc_avpack_patch_status EQUAL 0)
    message(FATAL_ERROR "NativePC digital AV-pack compatibility patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nativepc_avpack.py" "${SDK}"
    RESULT_VARIABLE nativepc_avpack_sdk_test_status)
if(NOT nativepc_avpack_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "NativePC XGetAVPack SDK integration regression failed")
endif()
# Verify that the EoR HLE dispatcher can be removed from the SDK fixture
# without depending on unrelated body text before compiling shader/UP tests.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_6534_eor_dispatch.py" "${SDK}"
    RESULT_VARIABLE eor_dispatch_test_status)
if(NOT eor_dispatch_test_status EQUAL 0)
    message(FATAL_ERROR "USA 6534 EoR HLE dispatch normalization regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_eor_source_call_role_map.py"
    RESULT_VARIABLE eor_source_call_role_map_status)
if(NOT eor_source_call_role_map_status EQUAL 0)
    message(FATAL_ERROR "Original USA EoR source-call role map is incomplete")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_native_make_space.py"
    RESULT_VARIABLE native_make_space_cleanup_status)
if(NOT native_make_space_cleanup_status EQUAL 0)
    message(FATAL_ERROR "Legacy MakeSpace wrapper cleanup regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_native_tiling.py"
    RESULT_VARIABLE native_tiling_test_status)
if(NOT native_tiling_test_status EQUAL 0)
    message(FATAL_ERROR "Native EoR USA tiling patch regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_native_tiling.py" "${SDK}"
    RESULT_VARIABLE native_tiling_status)
if(NOT native_tiling_status EQUAL 0)
    message(FATAL_ERROR "Native EoR USA tiling call-through patch rejected")
endif()
# Enforce literal PPC_FUNC source-owner overrides, their original call-through
# bodies, exact USA vtable/mesh evidence, and the shared NativePC/XEX TLS state.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_hulk_eor_source_scope_hooks.py"
    RESULT_VARIABLE eor_source_scope_test_status)
if(NOT eor_source_scope_test_status EQUAL 0)
    message(FATAL_ERROR "Direct XEX USA EoR shader/item source-scope regression failed")
endif()
# Keep the original USA switch address tied to the exact bctr, not its function
# prologue. The build-time PE audit verifies the actual halfword table bytes.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_hulk_indirect_dispatch_codegen.py"
    --config-only
    RESULT_VARIABLE usa_indirect_dispatch_config_status)
if(NOT usa_indirect_dispatch_config_status EQUAL 0)
    message(FATAL_ERROR "USA original indirect-dispatch configuration regression failed")
endif()
# Exercise the real patched shader functions before the expensive host build.
if(HULK_XEX_BUILD_RUNTIME)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_shader_sdk.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE shader_test_status)
    if(NOT shader_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native shader SDK regression failed")
    endif()
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_6534_events.py" "${SDK}"
    RESULT_VARIABLE event_patch_status)
if(NOT event_patch_status EQUAL 0)
    message(FATAL_ERROR "Hulk native GPU event patch rejected")
endif()
# The direct blend test below compares this copied header with the shared
# EoR source contract. Keep the SDK-side include available before running it.
configure_file("../src/eor_original_blend.h"
    "${SDK}/runtime/gpu/eor_original_blend.h" COPYONLY)
if(HULK_XEX_BUILD_RUNTIME)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_blend_sdk.py" --sdk "${SDK}"
        --compiler clang++
        RESULT_VARIABLE blend_test_status)
    if(NOT blend_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native blend equation regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_d3d12_query_segments.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE query_segment_test_status)
    if(NOT query_segment_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk D3D12 query segmentation regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_query_lifetime.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE vulkan_lifetime_test_status)
    if(NOT vulkan_lifetime_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan query/retirement regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_uniforms.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE vulkan_uniform_test_status)
    if(NOT vulkan_uniform_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan native constant binding regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_streams.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE vulkan_stream_test_status)
    if(NOT vulkan_stream_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan native vertex stream ownership regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_upload.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE vulkan_upload_test_status)
    if(NOT vulkan_upload_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan native upload ownership regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_recording.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE vulkan_recording_test_status)
    if(NOT vulkan_recording_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan recording regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_wsi.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE vulkan_wsi_test_status)
    if(NOT vulkan_wsi_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan WSI acquire regression failed")
    endif()
endif()
# Shared native save root, validated original envelope and durable transaction.
foreach(name native_windows_save_root native_save_commit native_save_metadata)
    configure_file("../src/${name}.h" "${SDK}/runtime/xam/${name}.h" COPYONLY)
endforeach()
configure_file("src/sdk/hulk_6534_save_slot.h"
    "${SDK}/runtime/xam/hulk_6534_save_slot.h" COPYONLY)
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nativepc_boot_preflight.py"
    RESULT_VARIABLE nativepc_boot_save_fixture_status)
if(NOT nativepc_boot_save_fixture_status EQUAL 0)
    message(FATAL_ERROR "Hulk kernel boot/save patch composition regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_6534_saves.py" "${SDK}"
    RESULT_VARIABLE save_patch_status)
if(NOT save_patch_status EQUAL 0)
    message(FATAL_ERROR "Hulk native Documents save patch rejected")
endif()
# boot.cpp is pinned and rewritten by the native-save patcher above. Only
# after that exact-source validation may the independent AV-pack preflight edit it.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nativepc_boot_preflight.py"
    RESULT_VARIABLE nativepc_boot_preflight_fixture_status)
if(NOT nativepc_boot_preflight_fixture_status EQUAL 0)
    message(FATAL_ERROR "USA XGetAVPack boot preflight fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_nativepc_boot_preflight.py" "${SDK}"
    RESULT_VARIABLE nativepc_boot_preflight_patch_status)
if(NOT nativepc_boot_preflight_patch_status EQUAL 0)
    message(FATAL_ERROR "USA XGetAVPack boot preflight SDK patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nativepc_boot_preflight.py" "${SDK}"
    RESULT_VARIABLE nativepc_boot_preflight_sdk_test_status)
if(NOT nativepc_boot_preflight_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "USA XGetAVPack boot preflight SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}" -m py_compile
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_6534_saves.py"
    RESULT_VARIABLE save_patcher_syntax_status)
if(NOT save_patcher_syntax_status EQUAL 0)
    message(FATAL_ERROR "Hulk USA save patcher Python syntax check failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_6534_content_resolve.py" "${SDK}"
    RESULT_VARIABLE content_resolve_test_status)
if(NOT content_resolve_test_status EQUAL 0)
    message(FATAL_ERROR "USA XamContentResolve native save-path regression failed")
endif()
# Patch the pinned SDK into the single-executable USA guest runtime.
# Exercise synthetic patch fixtures before changing upstream files, then
# verify idempotency against every real patched SDK boundary below.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_static_dispatch.py"
    RESULT_VARIABLE static_dispatch_test_status)
if(NOT static_dispatch_test_status EQUAL 0)
    message(FATAL_ERROR "Hulk static XEX dispatcher patch regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_hulk_endvertices_capture_hooks.py"
    RESULT_VARIABLE endvertices_hook_test_status)
if(NOT endvertices_hook_test_status EQUAL 0)
    message(FATAL_ERROR "Hulk USA EndVertices call-site capture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_verify_endvertices_call_sites.py"
    RESULT_VARIABLE endvertices_binary_audit_test_status)
if(NOT endvertices_binary_audit_test_status EQUAL 0)
    message(FATAL_ERROR "Hulk USA EndVertices PE file-image audit regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_static_dispatch.py" "${SDK}"
    RESULT_VARIABLE static_dispatch_patch_status)
if(NOT static_dispatch_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX static builtin dispatcher patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_static_dispatch.py" "${SDK}"
    RESULT_VARIABLE static_dispatch_sdk_test_status)
if(NOT static_dispatch_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX static single-executable SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_import_thunks.py" "${SDK}"
    RESULT_VARIABLE import_thunk_patch_status)
if(NOT import_thunk_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX external function-import thunk patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xma_input_cursor.py"
    RESULT_VARIABLE xma_cursor_fixture_test_status)
if(NOT xma_cursor_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "XMA input-cursor patch fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_xma_input_cursor.py" "${SDK}"
    RESULT_VARIABLE xma_cursor_patch_status)
if(NOT xma_cursor_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XMA input-cursor runtime patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xma_input_cursor.py" "${SDK}"
    RESULT_VARIABLE xma_cursor_sdk_test_status)
if(NOT xma_cursor_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned XMA input-cursor SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xma_padding.py"
    RESULT_VARIABLE xma_padding_fixture_test_status)
if(NOT xma_padding_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "XMA packet padding fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_xma_padding.py" "${SDK}"
    RESULT_VARIABLE xma_padding_patch_status)
if(NOT xma_padding_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XMA packet padding patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xma_padding.py" "${SDK}"
    RESULT_VARIABLE xma_padding_sdk_test_status)
if(NOT xma_padding_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned XMA packet padding SDK regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_lazy_device_roots.py"
    RESULT_VARIABLE lazy_device_root_fixture_test_status)
if(NOT lazy_device_root_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "Lazy virtual device-root filesystem fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_lazy_device_roots.py" "${SDK}"
    RESULT_VARIABLE lazy_device_root_patch_status)
if(NOT lazy_device_root_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX lazy virtual device-root patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_lazy_device_roots.py" "${SDK}"
    RESULT_VARIABLE lazy_device_root_sdk_test_status)
if(NOT lazy_device_root_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEX lazy device-root SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nt_protect_virtual_memory.py"
    RESULT_VARIABLE nt_protect_fixture_test_status)
if(NOT nt_protect_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "NtProtectVirtualMemory patch fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_nt_protect_virtual_memory.py" "${SDK}"
    RESULT_VARIABLE nt_protect_patch_status)
if(NOT nt_protect_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA NtProtectVirtualMemory patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nt_protect_virtual_memory.py" "${SDK}"
    RESULT_VARIABLE nt_protect_sdk_test_status)
if(NOT nt_protect_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA NtProtectVirtualMemory SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_ob_open_object_by_name.py"
    RESULT_VARIABLE ob_open_name_fixture_test_status)
if(NOT ob_open_name_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "ObOpenObjectByName patch fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_ob_open_object_by_name.py" "${SDK}"
    RESULT_VARIABLE ob_open_name_patch_status)
if(NOT ob_open_name_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA ObOpenObjectByName patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_ob_open_object_by_name.py" "${SDK}"
    RESULT_VARIABLE ob_open_name_sdk_test_status)
if(NOT ob_open_name_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA ObOpenObjectByName SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_rtl_compare_memory.py"
    RESULT_VARIABLE rtl_compare_memory_fixture_test_status)
if(NOT rtl_compare_memory_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "RtlCompareMemory patch fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_rtl_compare_memory.py" "${SDK}"
    RESULT_VARIABLE rtl_compare_memory_patch_status)
if(NOT rtl_compare_memory_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA RtlCompareMemory HLE patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_rtl_compare_memory.py" "${SDK}"
    RESULT_VARIABLE rtl_compare_memory_sdk_test_status)
if(NOT rtl_compare_memory_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA RtlCompareMemory SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_usa_kernel_imports.py"
    RESULT_VARIABLE usa_kernel_imports_fixture_test_status)
if(NOT usa_kernel_imports_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "USA kernel import patch fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_usa_kernel_imports.py" "${SDK}"
    RESULT_VARIABLE usa_kernel_imports_patch_status)
if(NOT usa_kernel_imports_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA kernel imports patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_usa_kernel_imports.py" "${SDK}"
    RESULT_VARIABLE usa_kernel_imports_sdk_test_status)
if(NOT usa_kernel_imports_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA kernel import SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xaudio_render_driver.py"
    RESULT_VARIABLE xaudio_render_fixture_test_status)
if(NOT xaudio_render_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "USA XAudio render-driver fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_xaudio_render_driver.py" "${SDK}"
    RESULT_VARIABLE xaudio_render_patch_status)
if(NOT xaudio_render_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA XAudio render-driver patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xaudio_render_driver.py" "${SDK}"
    RESULT_VARIABLE xaudio_render_sdk_test_status)
if(NOT xaudio_render_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA XAudio render-driver SDK regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_pool_video_imports.py"
    RESULT_VARIABLE pool_video_fixture_test_status)
if(NOT pool_video_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "USA pool/video import fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_pool_video_imports.py" "${SDK}"
    RESULT_VARIABLE pool_video_patch_status)
if(NOT pool_video_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA pool/video import patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_pool_video_imports.py" "${SDK}"
    RESULT_VARIABLE pool_video_sdk_test_status)
if(NOT pool_video_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA pool/video import SDK regression failed")
endif()
# USA XEX .xidata contains executable PPC branch thunks without .pdata rows.
# Seed exact lis/addi/mtctr/bctr entries and their verified code targets before
# the SDK builds the dispatch table; never gap-fill the surrounding data table.
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xidata_thunks.py"
    RESULT_VARIABLE xidata_thunk_fixture_test_status)
if(NOT xidata_thunk_fixture_test_status EQUAL 0)
    message(FATAL_ERROR "USA .xidata thunk fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_xidata_thunks.py" "${SDK}"
    RESULT_VARIABLE xidata_thunk_patch_status)
if(NOT xidata_thunk_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEXRecomp USA .xidata thunk patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xidata_thunks.py" "${SDK}"
    RESULT_VARIABLE xidata_thunk_sdk_test_status)
if(NOT xidata_thunk_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned XEXRecomp USA .xidata SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nt_pulse_signal_wait.py"
    RESULT_VARIABLE pulse_signal_wait_fixture_status)
if(NOT pulse_signal_wait_fixture_status EQUAL 0)
    message(FATAL_ERROR "NtPulseEvent/SignalAndWait fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_nt_pulse_signal_wait.py" "${SDK}"
    RESULT_VARIABLE pulse_signal_wait_patch_status)
if(NOT pulse_signal_wait_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA NtPulseEvent/SignalAndWait patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_nt_pulse_signal_wait.py" "${SDK}"
    RESULT_VARIABLE pulse_signal_wait_sdk_test_status)
if(NOT pulse_signal_wait_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA NtPulseEvent/SignalAndWait SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xmsg_system_process_call.py"
    RESULT_VARIABLE xmsg_system_call_fixture_status)
if(NOT xmsg_system_call_fixture_status EQUAL 0)
    message(FATAL_ERROR "XMsgSystemProcessCall patch fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_xmsg_system_process_call.py" "${SDK}"
    RESULT_VARIABLE xmsg_system_call_patch_status)
if(NOT xmsg_system_call_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA XMsgSystemProcessCall patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_xmsg_system_process_call.py" "${SDK}"
    RESULT_VARIABLE xmsg_system_call_sdk_test_status)
if(NOT xmsg_system_call_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA XMsgSystemProcessCall SDK integration regression failed")
endif()
if(HULK_XEX_BUILD_RUNTIME)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_native_save_slot.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE save_test_status)
    if(NOT save_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native save transaction regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_native_save_stage.py" "${SDK}"
        --compiler clang++
        RESULT_VARIABLE save_stage_test_status)
    if(NOT save_stage_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native stage lifetime regression failed")
    endif()
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_audit_usa_import_surface.py"
    RESULT_VARIABLE usa_import_surface_fixture_status)
if(NOT usa_import_surface_fixture_status EQUAL 0)
    message(FATAL_ERROR "USA generated import-surface fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_ffmpeg_pin.py"
    RESULT_VARIABLE ffmpeg_pin_fixture_status)
if(NOT ffmpeg_pin_fixture_status EQUAL 0)
    message(FATAL_ERROR "FFmpeg immutable-asset fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_ffmpeg_pin.py" "${SDK}"
    RESULT_VARIABLE ffmpeg_pin_patch_status)
if(NOT ffmpeg_pin_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned FFmpeg SDK dependency patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_ffmpeg_pin.py" "${SDK}"
    RESULT_VARIABLE ffmpeg_pin_sdk_status)
if(NOT ffmpeg_pin_sdk_status EQUAL 0)
    message(FATAL_ERROR "Pinned FFmpeg SDK integration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_hulk_usa_missing_imports.py" "${SDK}"
    RESULT_VARIABLE usa_xam_backport_status)
if(NOT usa_xam_backport_status EQUAL 0)
    message(FATAL_ERROR "USA XAM import backport/registration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_usa_net_imports.py"
    RESULT_VARIABLE usa_net_fixture_status)
if(NOT usa_net_fixture_status EQUAL 0)
    message(FATAL_ERROR "USA XAM Winsock/XNet import fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_usa_net_imports.py" "${SDK}"
    RESULT_VARIABLE usa_net_patch_status)
if(NOT usa_net_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA XAM Winsock/XNet imports patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_usa_net_imports.py" "${SDK}"
    RESULT_VARIABLE usa_net_sdk_test_status)
if(NOT usa_net_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "USA XAM Winsock/XNet SDK registration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_usa_content_imports.py"
    RESULT_VARIABLE usa_content_fixture_status)
if(NOT usa_content_fixture_status EQUAL 0)
    message(FATAL_ERROR "USA XAM content import fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_usa_content_imports.py" "${SDK}"
    RESULT_VARIABLE usa_content_patch_status)
if(NOT usa_content_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned USA XAM content-thumbnail imports patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_usa_content_imports.py" "${SDK}"
    RESULT_VARIABLE usa_content_sdk_test_status)
if(NOT usa_content_sdk_test_status EQUAL 0)
    message(FATAL_ERROR "USA XAM content-thumbnail SDK registration regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_audit_usa_import_records.py"
    RESULT_VARIABLE usa_import_record_fixture_status)
if(NOT usa_import_record_fixture_status EQUAL 0)
    message(FATAL_ERROR "HULKPC01 USA function/variable import audit fixture failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_missing_variable_thunks.py"
    RESULT_VARIABLE missing_variable_fixture_status)
if(NOT missing_variable_fixture_status EQUAL 0)
    message(FATAL_ERROR "Missing imported-function variable thunk fixture regression failed")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_missing_variable_thunks.py" "${SDK}"
    RESULT_VARIABLE missing_variable_patch_status)
if(NOT missing_variable_patch_status EQUAL 0)
    message(FATAL_ERROR "Pinned SDK missing-variable thunk patch rejected")
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_patch_sdk_missing_variable_thunks.py" "${SDK}"
    RESULT_VARIABLE missing_variable_sdk_status)
if(NOT missing_variable_sdk_status EQUAL 0)
    message(FATAL_ERROR "Pinned SDK missing-variable thunk integration regression failed")
endif()
include("${SDK}/cmake/XexRecomp.cmake")
# NativePC translates Xenos shader code on the CPU and renders through its
# independent Vulkan host. Never compile/link the legacy DXC/D3D compiler
# or the old renderer selector into the direct executable.
list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX
    "/runtime/gpu/(compiler|renderer)\\.cpp$")

# Hash only original-code override identities, not C++ implementation bodies.
# This lightweight check runs each build; Ninja restat preserves all unchanged
# generated outputs and object files. The actual SDK generator remains pinned.
set(HULK_XEX_OVERRIDE_STAMP "${CMAKE_CURRENT_BINARY_DIR}/hulk-override-inputs.json")
add_custom_target(hulk_xex_override_inventory
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/override_inventory.py"
      "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/config/game.overrides"
      "${HULK_XEX_OVERRIDE_STAMP}"
    BYPRODUCTS "${HULK_XEX_OVERRIDE_STAMP}"
    VERBATIM)
file(GLOB_RECURSE HULK_XEX_CONFIG_INPUTS CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${CMAKE_CURRENT_SOURCE_DIR}/config/*.toml" "${SDK}/xdk/*.toml")
# Source profile files are read independently by profile_check.py.
set(HULK_XEX_PROFILE_INPUTS
    "${CMAKE_CURRENT_SOURCE_DIR}/profile/6534/layout.toml"
    "${CMAKE_CURRENT_SOURCE_DIR}/profile/6534/signatures.toml")
set(HULK_XEX_SCAN_STAMP "${CMAKE_CURRENT_BINARY_DIR}/hulk-scan.stamp")
add_custom_command(OUTPUT "${HULK_XEX_SCAN_STAMP}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py"
      --scan "$<TARGET_FILE:xex_symbols>" --sdk "${SDK}" --xex "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
    COMMAND "${CMAKE_COMMAND}" -E touch "${HULK_XEX_SCAN_STAMP}"
    DEPENDS xex_symbols "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
      "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py" ${HULK_XEX_CONFIG_INPUTS} ${HULK_XEX_PROFILE_INPUTS}
    VERBATIM)
add_custom_target(hulk_xex_scan DEPENDS "${HULK_XEX_SCAN_STAMP}")
# The runtime and certified game build use the same actual generated-code
# target below, not a redundant second generated tree. Scanner/recompiler
# research alone keeps a separately incremental private probe.
if(NOT HULK_XEX_BUILD_CERTIFIED AND NOT HULK_XEX_BUILD_RUNTIME)
    set(HULK_XEX_PROBE "${CMAKE_CURRENT_BINARY_DIR}/private-codegen-probe")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
    file(STRINGS config/game.toml probe_partition_line REGEX "^partitions *=")
    string(REGEX MATCH "^[ ]*partitions[ ]*=[ ]*([0-9]+)[ ]*$" probe_partition_match "${probe_partition_line}")
    if(NOT probe_partition_match OR CMAKE_MATCH_1 LESS 1 OR CMAKE_MATCH_1 GREATER 1024)
        message(FATAL_ERROR "Invalid or ambiguous game.toml partition count")
    endif()
    math(EXPR probe_last "${CMAKE_MATCH_1} - 1")
    set(probe_outputs)
    foreach(i RANGE ${probe_last})
        list(APPEND probe_outputs "${HULK_XEX_PROBE}/ppc_recomp.${i}.cpp")
    endforeach()
    add_custom_command(OUTPUT "${HULK_XEX_PROBE}/codegen.stamp"
        BYPRODUCTS ${probe_outputs}
          "${HULK_XEX_PROBE}/ppc_func_mapping.cpp" "${HULK_XEX_PROBE}/host_bodies.cpp"
          "${HULK_XEX_PROBE}/ppc_recomp_shared.h" "${HULK_XEX_PROBE}/image_symbols.h"
          "${HULK_XEX_PROBE}/hook_exports.h" "${HULK_XEX_PROBE}/exports.def"
          "${HULK_XEX_PROBE}/imports.def" "${HULK_XEX_PROBE}/overrides.txt"
          "${HULK_XEX_PROBE}/stubs.txt" "${HULK_XEX_PROBE}/image_sha1.cpp"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py"
          --xex "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
        COMMAND "$<TARGET_FILE:xex_recomp>" "${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml"
          "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex" "${HULK_XEX_PROBE}" --xdk "${SDK}/xdk"
        COMMAND "${CMAKE_COMMAND}" -E touch "${HULK_XEX_PROBE}/codegen.stamp"
        DEPENDS xex_recomp "${HULK_XEX_SCAN_STAMP}" "${HULK_XEX_OVERRIDE_STAMP}"
          hulk_xex_override_inventory "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
          ${HULK_XEX_CONFIG_INPUTS} ${HULK_XEX_PROFILE_INPUTS}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        VERBATIM)
    add_custom_target(hulk_xex_codegen DEPENDS "${HULK_XEX_PROBE}/codegen.stamp")
    add_dependencies(hulk_xex_codegen hulk_xex_scan hulk_xex_override_inventory)
endif()
if(HULK_XEX_BUILD_CERTIFIED OR HULK_XEX_BUILD_RUNTIME)
    if(HULK_XEX_BUILD_CERTIFIED)
        set(profile_gate --require-runtime)
    else()
        # The runtime candidate is built from the complete static USA 6534
        # layout. This does not assert that every runtime ABI or game path
        # has passed certification; profile_check keeps that gate separate.
        set(profile_gate --require-layout)
        message(STATUS "Building the direct XEXRecomp NativePC runtime candidate; gameplay certification remains separate.")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py"
        ${profile_gate} --xex "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
        RESULT_VARIABLE profile_status)
    if(NOT profile_status EQUAL 0)
        message(FATAL_ERROR "Incomplete 6534 profile: see profile_check output; no runtime candidate will be packaged.")
    endif()
    file(GLOB XEX_HOST_SOURCES CONFIGURE_DEPENDS src/common/*.cpp)
    # native_input_map.cpp is owned by native_port's hulk_native_core.
    # The direct executable receives that library transitively through the
    # EoR bridge/GPU/resource chain; do not compile the same TU into the EXE.
    # Same partition source as the pinned upstream template. The CMake
    # list of generated translation units must not diverge from game.toml.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
    file(STRINGS config/game.toml partition_line REGEX "^partitions *=")
    string(REGEX MATCH "^[ ]*partitions[ ]*=[ ]*([0-9]+)[ ]*$" partition_match "${partition_line}")
    if(NOT partition_match OR CMAKE_MATCH_1 LESS 1 OR CMAKE_MATCH_1 GREATER 1024)
        message(FATAL_ERROR "Invalid or ambiguous game.toml partition count")
    endif()
    set(GAME_PARTITIONS "${CMAKE_MATCH_1}")
    # Attach the USA recompilation to the established NativePC executable
    # name. The application, product filename and CMake target stay aligned.
    add_xex_image(incredible_hulk default.xex game.toml ${GAME_PARTITIONS} game)
    # patch_sdk_static_dispatch.py deliberately moves every generated USA PPC
    # translation unit into incredible_hulk.exe. There is no game-code DLL,
    # code.lib, delayimp path or LoadLibrary dependency in this one-PE layout.
    if(NOT TARGET incredible_hulk)
        message(FATAL_ERROR "XEXRecomp did not create the NativePC incredible_hulk executable target")
    endif()
    if(TARGET incredible_hulk_code)
        message(FATAL_ERROR "Static NativePC guest unexpectedly created a split incredible_hulk_code DLL target")
    endif()
    # Verify generated PPC sources remain on the x86-64/SSE2 floor after
    # the pinned VMX helper normalization.
    file(READ "${SDK}/cmake/XexRecomp.cmake" HULK_PATCHED_XEXRECOMP_CMAKE)
    foreach(_hulk_static_guest_marker IN ITEMS
        "COMPILE_DEFINITIONS HULK_XEX_STATIC_BUILTIN"
        "-march=x86-64"
        "-mno-avx"
        "-mno-avx2"
        "\${GEN_SOURCES}"
        "add_dependencies(\${target} recompile_\${target})")
        string(FIND "${HULK_PATCHED_XEXRECOMP_CMAKE}" "${_hulk_static_guest_marker}" _hulk_static_guest_position)
        if(_hulk_static_guest_position EQUAL -1)
            message(FATAL_ERROR "Pinned XEXRecomp static guest CMake patch is incomplete: ${_hulk_static_guest_marker}")
        endif()
    endforeach()
    string(FIND "${HULK_PATCHED_XEXRECOMP_CMAKE}" "add_library(\${target}_code SHARED" _hulk_split_guest_dll_position)
    if(NOT _hulk_split_guest_dll_position EQUAL -1)
        message(FATAL_ERROR "Pinned XEXRecomp still defines a split guest-code DLL")
    endif()
    message(STATUS "USA PPC code is statically linked into incredible_hulk.exe; x86-64/SSE2 floor, AVX/AVX2 disabled")

    # Produce the exact USA function-import inventory from the generated PPCImports[]
    # table and cross-reference it against native SDK export declarations.
    # This is report-only: missing optional imports are not silently stubbed as resolved.
    set(HULK_USA_IMPORT_MAPPING "${CMAKE_CURRENT_SOURCE_DIR}/generated/game/ppc_func_mapping.cpp")
    set(HULK_USA_IMPORT_AUDIT_JSON "${CMAKE_CURRENT_BINARY_DIR}/usa-import-surface-audit.json")
    add_custom_target(hulk_usa_import_surface_audit
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/audit_usa_import_surface.py"
            "${SDK}" "${HULK_USA_IMPORT_MAPPING}"
            --json "${HULK_USA_IMPORT_AUDIT_JSON}"
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/audit_usa_guest_thread_entries.py"
            "${HULK_USA_IMPORT_MAPPING}"
        DEPENDS recompile_incredible_hulk
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Auditing USA HLE imports and guest thread entrypoint mappings"
        VERBATIM)
    add_dependencies(incredible_hulk hulk_usa_import_surface_audit)
    # The SDK-created ${target}_code DLL already links against ${target};
    # that target edge makes the import audit a prerequisite transitively.
    # Do not add a parallel target edge here: keep one acyclic ordering path.
    # Normalize the authenticated USA guest image once at build time. The
    # retail executable receives its loaded address-space image and typed
    # loader metadata as a PE resource; it never opens default.xex at launch.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex")
    file(SHA1 "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex" HULK_XEX_BUILD_SHA1)
    add_executable(hulk_xex_image_pack
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_xex_image.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common/hulk_guest_image_format.cpp"
        "${SDK}/runtime/xex/xex.cpp"
        "${SDK}/runtime/xex/lzx.cpp"
        "${SDK}/runtime/kernel/crypto.cpp")
    target_include_directories(hulk_xex_image_pack PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common" "${SDK}/runtime")
    target_compile_options(hulk_xex_image_pack PRIVATE /EHsc)
    target_compile_definitions(hulk_xex_image_pack PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    set_target_properties(hulk_xex_image_pack PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    set(HULK_XEX_BUILTIN_IMAGE "${CMAKE_CURRENT_BINARY_DIR}/hulk_builtin_guest_image.bin")
    add_custom_command(OUTPUT "${HULK_XEX_BUILTIN_IMAGE}"
        COMMAND "$<TARGET_FILE:hulk_xex_image_pack>"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
            "${HULK_XEX_BUILTIN_IMAGE}" "${HULK_XEX_BUILD_SHA1}"
        DEPENDS hulk_xex_image_pack
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_xex_image.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/common/hulk_guest_image_format.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/common/hulk_guest_image_format.h"
        VERBATIM)
    add_custom_target(hulk_xex_builtin_image DEPENDS "${HULK_XEX_BUILTIN_IMAGE}")
    set(HULK_USA_IMPORT_RECORD_AUDIT_JSON "${CMAKE_CURRENT_BINARY_DIR}/usa-import-record-audit.json")
    add_custom_target(hulk_usa_import_record_audit
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/audit_usa_import_records.py"
            "${SDK}" "${HULK_XEX_BUILTIN_IMAGE}"
            --expected-sha1 "${HULK_XEX_BUILD_SHA1}"
            --json "${HULK_USA_IMPORT_RECORD_AUDIT_JSON}"
        DEPENDS hulk_xex_builtin_image
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Auditing serialized USA XEX function and variable import records"
        VERBATIM)
    # Do not assume a generated .rc source was retained in the final PE.
    # Write the authenticated guest image through the Win32 resource API after
    # linking, then reopen the exact EXE and decode it before the target passes.
    add_executable(hulk_embed_guest_image
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_guest_image.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common/hulk_guest_image_format.cpp")
    target_include_directories(hulk_embed_guest_image PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common" "${SDK}/runtime")
    target_compile_definitions(hulk_embed_guest_image PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(hulk_embed_guest_image PRIVATE /EHsc)
    set_target_properties(hulk_embed_guest_image PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_include_directories(incredible_hulk PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common")
    add_dependencies(incredible_hulk hulk_xex_builtin_image hulk_embed_guest_image hulk_usa_import_record_audit)
    add_custom_command(TARGET incredible_hulk POST_BUILD
        COMMAND "$<TARGET_FILE:hulk_embed_guest_image>"
            "$<TARGET_FILE:incredible_hulk>"
            "${HULK_XEX_BUILTIN_IMAGE}" "${HULK_XEX_BUILD_SHA1}"
        COMMENT "Embedding and verifying authenticated USA guest image in final NativePC PE"
        VERBATIM)
    # The pinned SDK's host tools and Win32 runtime use TOML++ parse_error
    # and C++ try/catch. clang-cl defaults to exceptions disabled unless
    # /EHsc is explicit. Keep this local to host/tool targets: generated PPC
    # code remains built with the upstream guest flags.
    # The project is guarded above to Windows clang-cl exclusively. Use
    # the explicit MSVC frontend option on all host/tool targets regardless
    # of CMake's separate MSVC boolean classification.
    target_compile_options(xex_symbols PRIVATE /EHsc)
    target_compile_options(xex_recomp PRIVATE /EHsc)
    target_compile_options(incredible_hulk PRIVATE /EHsc)
    # add_xex_image() is supplied by the pinned upstream SDK and does not
    # assign a language standard to its host executable. Do not rely on the
    # directory default: the Windows STL's <concepts> requires C++20 and
    # clang-cl otherwise parses it as C++14 (missing *_v/common_*_t traits).
    set_target_properties(incredible_hulk PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF)
    target_link_libraries(incredible_hulk PRIVATE shell32 ole32 uuid)

    # XEXRecomp owns the guest CPU/kernel; NativePort EoR Vulkan owns graphics.
    # One linked executable, with no ReX/Xenos runtime in this direct path.
    set(HULK_XEX_DILIGENT_SOURCE_DIR "" CACHE PATH
        "Pinned standalone DiligentCore checkout for the unified NativePC renderer")
    if(NOT HULK_XEX_DILIGENT_SOURCE_DIR OR
       NOT EXISTS "${HULK_XEX_DILIGENT_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR
            "Unified NativePC requires the pinned standalone DiligentCore source tree.")
    endif()
    set(HULK_NATIVE_EOR_VULKAN_ONLY ON CACHE BOOL "" FORCE)
    set(HULK_BUILD_XEX_COMPAT_CORE ON CACHE BOOL "Build the transitional XEX guest ABI adapter" FORCE)
    set(HULK_ENABLE_XMA_COMPAT_DECODER ON CACHE BOOL "Enable XMA for the transitional XEX candidate" FORCE)
    set(HULK_BUILD_XBOX_AUDIO_COMPAT ON CACHE BOOL "Build the transitional FEV/FSB3 audio adapter" FORCE)
    set(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT ON CACHE BOOL "Build the transitional IND/ARC source adapter" FORCE)
    set(HULK_NATIVE_DILIGENT_SOURCE_DIR "${HULK_XEX_DILIGENT_SOURCE_DIR}" CACHE PATH "" FORCE)
    # Release NativePC must run on x64 CPUs without AVX/AVX2.
    # Override reused CMake cache values to preserve the portable baseline.
    set(HULK_NATIVE_AVX2 OFF CACHE BOOL
        "Keep NativePC Vulkan on the portable x64 baseline" FORCE)
    # The direct XEX target is created by add_xex_image() above. The EoR
    # bridge is compiled once as hulk_xex_eor_bridge below; tell native_port
    # not to attach the same bridge translation units to incredible_hulk too.
    set(HULK_XEX_DIRECT_BRIDGE_OWNS_EOR_SOURCES ON)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_CURRENT_BINARY_DIR}/hulk_native_eor")
    # Only the transitional FEV/FSB3 audio adapter decodes original XMA with
    # the pinned LGPL FFmpeg runtime. The native host core has no event-bank,
    # FSB3, XAudio2 mixer or FFmpeg dependency.
    if(NOT TARGET hulk_xbox_audio_compat OR
       NOT EXISTS "${ffmpeg_SOURCE_DIR}/include/libavcodec/avcodec.h")
        message(FATAL_ERROR "Native FSB3 XMA requires the isolated audio adapter and pinned FFmpeg headers.")
    endif()
    target_include_directories(hulk_xbox_audio_compat PRIVATE "${ffmpeg_SOURCE_DIR}/include")
    target_compile_definitions(hulk_xbox_audio_compat PRIVATE HULK_NATIVE_FFMPEG_AVAILABLE=1)
    # Diligent-Common (including Array2DTools.cpp) and the Vulkan engine
    # instantiate Diligent::ThrowIf<true>, which contains std::runtime_error.
    # clang-cl disables C++ exceptions by default. Apply /EHsc through the
    # Diligent-only interface target so every dependent DiligentCore module
    # gets exception support; generated PPC and incredible_hulk keep their own
    # upstream exception policy because they do not consume this interface.
    if(MSVC)
        if(NOT TARGET Diligent-BuildSettings OR NOT TARGET Diligent-Common)
            message(FATAL_ERROR "Pinned DiligentCore exception-policy targets are unavailable")
        endif()
        target_compile_options(Diligent-BuildSettings INTERFACE /EHsc)
        target_compile_options(Diligent-Win32Platform PRIVATE /EHsc)
        target_compile_options(Diligent-BasicPlatform PRIVATE /EHsc)

        # SPIRV-Tools and SPIRV-Cross are separate third-party projects. They
        # do not consume Diligent-BuildSettings, and clang-cl's default is
        # still -fno-exceptions for their objects. Their headers and sources
        # explicitly throw (spirv_common.hpp, spirv_parser.cpp,
        # spirv_cross.cpp); enable synchronous C++ exceptions on the exact
        # static libraries linked by the Vulkan shader pipeline.
        foreach(_target IN ITEMS
            SPIRV-Tools-static
            SPIRV-Tools-opt
            spirv-cross-core
            spirv-cross-glsl
            Diligent-ShaderTools)
            if(TARGET ${_target})
                target_compile_options(${_target} PRIVATE /EHsc)
            endif()
        endforeach()
        if(NOT TARGET spirv-cross-core)
            message(FATAL_ERROR "Pinned DiligentCore Vulkan requires spirv-cross-core")
        endif()
    endif()
    add_library(hulk_xex_eor_bridge STATIC
        ../src/eor_xdk_hook_bridge.cpp
        ../src/eor_xex_host_bridge.cpp
        ../src/eor_xdk_fmod_bridge.cpp
        ../src/eor_win32_startup.cpp
        ../src/eor_xdk_guest_memory.cpp)
    set_target_properties(hulk_xex_eor_bridge PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF)
    target_include_directories(hulk_xex_eor_bridge BEFORE PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/compat"
        "${CMAKE_CURRENT_SOURCE_DIR}/../src"
        "${SDK}/runtime")
    target_compile_definitions(hulk_xex_eor_bridge PRIVATE
        HULK_EOR_ONLY=1 HULK_XEX_RUNTIME=1 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(hulk_xex_eor_bridge PRIVATE /EHsc)
    # These host-only files contain the rollback try/catch in the inline
    # XEX mode guard. Pin the option on the translation units themselves so
    # no transitive target flag can leave them with exceptions disabled.
    set_source_files_properties(
        ../src/eor_xdk_hook_bridge.cpp
        ../src/eor_xex_host_bridge.cpp
        PROPERTIES COMPILE_OPTIONS "/EHsc")
    if(NOT TARGET hulk_xex_compat_core)
        message(FATAL_ERROR "Direct XEX bridge requires its isolated guest ABI adapter")
    endif()
    if(NOT TARGET hulk_xbox_audio_compat)
        message(FATAL_ERROR "Direct XEX bridge requires its isolated FEV/FSB3 audio adapter")
    endif()
    target_link_libraries(hulk_xex_eor_bridge PUBLIC
        hulk_eor_native_gpu hulk_xex_compat_core hulk_xbox_audio_compat
        hulk_original_archive_compat)
    target_include_directories(incredible_hulk BEFORE PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/compat"
        "${CMAKE_CURRENT_SOURCE_DIR}/../src")
    target_compile_definitions(incredible_hulk PRIVATE HULK_EOR_ONLY=1 HULK_XEX_RUNTIME=1)
    target_link_libraries(incredible_hulk PRIVATE hulk_xex_eor_bridge)
    # Guest memory and XEX source-capture state belong to hulk_xex_compat_core,
    # not to the native resource/GPU libraries.
    target_include_directories(incredible_hulk PRIVATE ../src)
    # Make the SDK scanner a prerequisite for the actual recompiler,
    # before its generated symbols can be consumed by the host build.
    # Pinned upstream FindOverrides scans all title src files and the optional
    # saved address list. Its original CMake rule omits this input. Append
    # the exact semantic inventory to that rule without editing upstream.
    add_custom_command(OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/generated/game/codegen.stamp"
        APPEND DEPENDS "${HULK_XEX_OVERRIDE_STAMP}" hulk_xex_override_inventory
          "${HULK_XEX_SCAN_STAMP}")
    add_dependencies(recompile_incredible_hulk hulk_xex_scan hulk_xex_override_inventory)
    add_custom_target(hulk_xex_codegen)
    add_dependencies(hulk_xex_codegen recompile_incredible_hulk)
endif()
# Portable USA 6534 ABI regressions belong to the direct XEX runtime path.
# Build and run them explicitly before scanner/codegen; assertions remain active in Release.
include(CTest)
if(HULK_XEX_BUILD_RUNTIME AND BUILD_TESTING)
    find_package(Threads REQUIRED)
    set(HULK_XEX_ABI_TEST_TARGETS)
    foreach(_test IN ITEMS
        event_test
        indexed_up_test
        fence_delivery_test
        query_samples_test
        test_tu1_semantics
        gpu_hash_test
        eor_guest_bridge_state_test
        cvar_compat_test
        rtl_compare_memory_test)
        set(_target "hulk_xex_${_test}")
        add_executable(${_target} "${CMAKE_CURRENT_SOURCE_DIR}/tests/${_test}.cpp")
        set_target_properties(${_target} PROPERTIES
            CXX_STANDARD 20
            CXX_STANDARD_REQUIRED ON)
        target_include_directories(${_target} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/../src"
            "${CMAKE_CURRENT_SOURCE_DIR}/compat")
        if(_test STREQUAL "gpu_hash_test")
            target_sources(${_target} PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src/common/hulk_xex_gpu_hash.cpp")
        endif()
        if(MSVC)
            target_compile_options(${_target} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${_target} PRIVATE -UNDEBUG)
        endif()
        if(_test STREQUAL "eor_guest_bridge_state_test" OR
           _test STREQUAL "cvar_compat_test")
            if(MSVC)
                target_compile_options(${_target} PRIVATE /EHsc)
            else()
                target_compile_options(${_target} PRIVATE -fexceptions)
            endif()
        endif()
        if(_test STREQUAL "event_test" OR
           _test STREQUAL "eor_guest_bridge_state_test")
            target_link_libraries(${_target} PRIVATE Threads::Threads)
        endif()
        add_test(NAME ${_target} COMMAND ${_target})
        list(APPEND HULK_XEX_ABI_TEST_TARGETS ${_target})
    endforeach()
    add_custom_target(hulk_xex_abi_tests DEPENDS ${HULK_XEX_ABI_TEST_TARGETS})

    # Compile and execute the actual pinned SDK VMX helpers with SSSE3 and
    # SSE4.1 explicitly disabled. This guards both buildability and the
    # operation semantics used by generated PPC guest code.
    add_executable(hulk_xex_vmx_sse2_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/vmx_sse2_test.cpp")
    set_target_properties(hulk_xex_vmx_sse2_test PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF)
    # Put the exact freestanding compatibility headers first so this
    # regression also checks the same <cmath> API used by generated PPC TUs.
    target_include_directories(hulk_xex_vmx_sse2_test BEFORE PRIVATE
        "${SDK}/runtime/cpu/freestanding"
        "${SDK}/runtime")
    if(MSVC)
        target_compile_options(hulk_xex_vmx_sse2_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(hulk_xex_vmx_sse2_test PRIVATE -UNDEBUG)
    endif()
    target_compile_options(hulk_xex_vmx_sse2_test PRIVATE
        -mno-ssse3 -mno-sse4.1 -mno-avx -mno-avx2)
    add_test(NAME hulk_xex_vmx_sse2_test COMMAND hulk_xex_vmx_sse2_test)
    add_dependencies(hulk_xex_abi_tests hulk_xex_vmx_sse2_test)

    add_executable(hulk_xex_image_format_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/xex_image_format_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common/hulk_guest_image_format.cpp")
    target_include_directories(hulk_xex_image_format_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common" "${SDK}/runtime")
    set_target_properties(hulk_xex_image_format_test PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(hulk_xex_image_format_test PRIVATE /UNDEBUG /EHsc)
    else()
        target_compile_options(hulk_xex_image_format_test PRIVATE -UNDEBUG -fexceptions)
    endif()
    add_test(NAME hulk_xex_image_format_test COMMAND hulk_xex_image_format_test)
    add_dependencies(hulk_xex_abi_tests hulk_xex_image_format_test)

    # Exercise the exact mapping code linked into the direct runtime.
    add_executable(hulk_xex_native_input_map_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../tests/native_input_map_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/../src/launcher/native_input_map.cpp")
    set_target_properties(hulk_xex_native_input_map_test PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED ON)
    target_include_directories(hulk_xex_native_input_map_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../src")
    if(MSVC)
        target_compile_options(hulk_xex_native_input_map_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(hulk_xex_native_input_map_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME hulk_xex_native_input_map_test COMMAND hulk_xex_native_input_map_test)
    add_dependencies(hulk_xex_abi_tests hulk_xex_native_input_map_test)

    # Compile the actual original-UI prompt resolver and PC/QTE key assets
    # with the direct Windows host before producing a runtime package.
    add_executable(hulk_xex_native_ui_prompt_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../../ci/eor_native_ui_prompts_test.cpp")
    set_target_properties(hulk_xex_native_ui_prompt_test PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED ON)
    target_include_directories(hulk_xex_native_ui_prompt_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../src")
    if(MSVC)
        target_compile_options(hulk_xex_native_ui_prompt_test PRIVATE /UNDEBUG /EHsc)
    else()
        target_compile_options(hulk_xex_native_ui_prompt_test PRIVATE -UNDEBUG -fexceptions)
    endif()
    add_test(NAME hulk_xex_native_ui_prompt_test COMMAND hulk_xex_native_ui_prompt_test)
    add_dependencies(hulk_xex_abi_tests hulk_xex_native_ui_prompt_test)
endif()
