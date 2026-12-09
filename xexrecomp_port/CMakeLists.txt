cmake_minimum_required(VERSION 3.25)
project(HulkXexNative LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32 OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "Use the pinned upstream Windows Clang/Ninja build environment.")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)
option(HULK_XEX_BUILD_GAME "Certified direct XEX runtime release target" OFF)
option(HULK_XEX_BUILD_QA "Private compilation-only XEXRecomp integration test" OFF)
if(HULK_XEX_BUILD_GAME AND HULK_XEX_BUILD_QA)
    message(FATAL_ERROR "QA and certified release modes are mutually exclusive")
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
file(MAKE_DIRECTORY "${SDK}/xdk/6534")
foreach(name layout signatures)
    configure_file("profile/6534/${name}.toml" "${SDK}/xdk/6534/${name}.toml" COPYONLY)
endforeach()
# The fetched SDK is a private build dependency; do not change upstream.
configure_file("src/sdk/hulk_6534_predication.h"
    "${SDK}/runtime/xdk/hulk_6534_predication.h" COPYONLY)
configure_file("src/sdk/hulk_6534_indexed_up.h"
    "${SDK}/runtime/xdk/hulk_6534_indexed_up.h" COPYONLY)
configure_file("src/sdk/hulk_6534_event.h"
    "${SDK}/runtime/xdk/hulk_6534_event.h" COPYONLY)
# Reuse the same verified USA watchdog as the active EoR port.
configure_file("../native_port/src/eor_native_gpu_watchdog.h"
    "${SDK}/runtime/xdk/eor_native_gpu_watchdog.h" COPYONLY)
configure_file("../native_port/src/eor_engine_index_allocation.h"
    "${SDK}/runtime/xdk/eor_engine_index_allocation.h" COPYONLY)
configure_file("src/sdk/hulk_6534_query_samples.h"
    "${SDK}/runtime/gpu/hulk_6534_query_samples.h" COPYONLY)
configure_file("src/sdk/hulk_6534_fence_delivery.h"
    "${SDK}/runtime/gpu/hulk_6534_fence_delivery.h" COPYONLY)
# Share the verified EoR alpha-equation semantics; no duplicate decoder.
configure_file("../native_port/src/eor_original_blend.h"
    "${SDK}/runtime/gpu/eor_original_blend.h" COPYONLY)
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_6534.py" "${SDK}"
    RESULT_VARIABLE sdk_patch_status)
if(NOT sdk_patch_status EQUAL 0)
    message(FATAL_ERROR "Hulk XDK 6534 source patch rejected")
endif()
# Exercise the real patched shader functions before the expensive host build.
if(HULK_XEX_BUILD_QA)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_shader_sdk.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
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
if(HULK_XEX_BUILD_QA)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_blend_sdk.py" --sdk "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE blend_test_status)
    if(NOT blend_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native blend equation regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_d3d12_query_segments.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE query_segment_test_status)
    if(NOT query_segment_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk D3D12 query segmentation regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_query_lifetime.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE vulkan_lifetime_test_status)
    if(NOT vulkan_lifetime_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan query/retirement regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_uniforms.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE vulkan_uniform_test_status)
    if(NOT vulkan_uniform_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan native constant binding regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_streams.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE vulkan_stream_test_status)
    if(NOT vulkan_stream_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan native vertex stream ownership regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_upload.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE vulkan_upload_test_status)
    if(NOT vulkan_upload_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan native upload ownership regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_recording.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE vulkan_recording_test_status)
    if(NOT vulkan_recording_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan recording regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_vulkan_wsi.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE vulkan_wsi_test_status)
    if(NOT vulkan_wsi_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk Vulkan WSI acquire regression failed")
    endif()
endif()
# Shared native save root, validated original envelope and durable transaction.
foreach(name native_windows_save_root native_save_commit native_save_metadata)
    configure_file("../native_port/src/${name}.h" "${SDK}/runtime/xam/${name}.h" COPYONLY)
endforeach()
configure_file("src/sdk/hulk_6534_save_slot.h"
    "${SDK}/runtime/xam/hulk_6534_save_slot.h" COPYONLY)
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_sdk_6534_saves.py" "${SDK}"
    RESULT_VARIABLE save_patch_status)
if(NOT save_patch_status EQUAL 0)
    message(FATAL_ERROR "Hulk native Documents save patch rejected")
endif()
if(HULK_XEX_BUILD_QA)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_native_save_slot.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE save_test_status)
    if(NOT save_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native save transaction regression failed")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_native_save_stage.py" "${SDK}"
        --compiler "${CMAKE_CXX_COMPILER}"
        RESULT_VARIABLE save_stage_test_status)
    if(NOT save_stage_test_status EQUAL 0)
        message(FATAL_ERROR "Hulk native stage lifetime regression failed")
    endif()
endif()
include("${SDK}/cmake/XexRecomp.cmake")
add_custom_target(hulk_xex_scan
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py"
      --scan "$<TARGET_FILE:xex_symbols>" --sdk "${SDK}" --xex "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
    DEPENDS xex_symbols
    VERBATIM)
# Run real upstream code generation while full runtime validation is
# still gated. Do not produce a misleading executable or release ZIP.
add_custom_target(hulk_xex_codegen
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py"
      --xex "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
    COMMAND "$<TARGET_FILE:xex_recomp>" "${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml"
      "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
      "${CMAKE_CURRENT_BINARY_DIR}/private-codegen-probe" --xdk "${SDK}/xdk"
    DEPENDS xex_recomp hulk_xex_scan
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)
if(HULK_XEX_BUILD_GAME OR HULK_XEX_BUILD_QA)
    if(HULK_XEX_BUILD_GAME)
        set(profile_gate --require-runtime)
    else()
        # Static profile completeness allows the integration to compile.
        # This is not a release eligibility or gameplay assertion.
        set(profile_gate --require-layout)
        message(STATUS "Private XEXRecomp QA only: do not publish this executable")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/profile_check.py"
        ${profile_gate} --xex "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex"
        RESULT_VARIABLE profile_status)
    if(NOT profile_status EQUAL 0)
        message(FATAL_ERROR "Incomplete 6534 runtime profile: see profile_check output. Existing NativePC release is unaffected.")
    endif()
    file(GLOB XEX_HOST_SOURCES CONFIGURE_DEPENDS src/common/*.cpp)
    # Same partition source as the pinned upstream template. The CMake
    # list of generated translation units must not diverge from game.toml.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
    file(STRINGS config/game.toml partition_line REGEX "^partitions *=")
    string(REGEX MATCH "^[ ]*partitions[ ]*=[ ]*([0-9]+)[ ]*$" partition_match "${partition_line}")
    if(NOT partition_match OR CMAKE_MATCH_1 LESS 1 OR CMAKE_MATCH_1 GREATER 1024)
        message(FATAL_ERROR "Invalid or ambiguous game.toml partition count")
    endif()
    set(GAME_PARTITIONS "${CMAKE_MATCH_1}")
    add_xex_image(HulkXexNative default.xex game.toml ${GAME_PARTITIONS} game)
    target_link_libraries(HulkXexNative PRIVATE shell32 ole32 uuid)
    # Make the SDK scanner a prerequisite for the actual recompiler,
    # before its generated symbols can be consumed by the host build.
    add_dependencies(recompile_HulkXexNative hulk_xex_scan)
endif()
