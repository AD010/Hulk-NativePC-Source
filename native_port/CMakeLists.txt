# incredible_hulk - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(incredible_hulk LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()

# Windows file version for the game executable.
set(HULK_VERSION 0.0.1)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Optional AVX2 is restricted to Diligent's native Vulkan implementation.
# The game, translated guest code and NativePC host keep the portable CPU baseline.
option(HULK_NATIVE_AVX2 "Enable AVX2 for Diligent Vulkan backend only (requires AVX2 CPU)" OFF)
option(HULK_BUILD_XEX_COMPAT_CORE "Build the isolated transitional XEX guest ABI adapter" OFF)
option(HULK_BUILD_XEX_COMPAT_TESTS "Build guest/XEX compatibility regressions separately from native host tests" OFF)
option(HULK_ENABLE_XMA_COMPAT_DECODER "Enable Xbox FSB3/XMA decoding only in transitional compatibility builds" OFF)
option(HULK_BUILD_XBOX_AUDIO_COMPAT "Build the original FEV/FSB3 audio adapter for transitional runtimes" OFF)
option(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT "Build original IND/ARC source readers for asset tools/tests" OFF)
option(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT_TESTS "Build IND/ARC adapter regressions separately from native host tests" OFF)
function(hulk_prepare_diligent_clangcl_release_flags)
    # DiligentCore evaluates both its MSVC and Clang option branches under
    # clang-cl. Its MSVC defaults inject /GL and /arch:AVX2 into every
    # Diligent dependency (including SPIRV-Tools), while its Clang defaults
    # inject -mavx2 globally. None belongs on the whole dependency graph:
    # clang-cl rejects /GL on ordinary objects, and the guest runtime must
    # not inherit an AVX2 requirement. Keep ISA opt-in scoped to the Vulkan
    # engine and Common targets via hulk_configure_diligent_cpu_isa().
    if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set(DILIGENT_MSVC_RELEASE_COMPILE_OPTIONS "" CACHE STRING
            "Disable Diligent MSVC-only release flags under clang-cl" FORCE)
        # Diligent's BasicFileSystem and platform layer contain real C++
        # throw/catch paths. clang-cl does not enable exception handling by
        # default, even inside this isolated third-party dependency tree.
        # Keep /EHsc on Diligent's INTERFACE build settings only; do not leak
        # it into generated PPC/guest targets or global compiler flags.
        set(DILIGENT_MSVC_COMPILE_OPTIONS "/EHsc" CACHE STRING
            "Enable C++ exceptions for the native DiligentCore host targets" FORCE)
        set(DILIGENT_CLANG_RELEASE_COMPILE_OPTIONS "" CACHE STRING
            "Keep Diligent clang-cl baseline portable; AVX2 is target-scoped" FORCE)
        message(STATUS "Diligent clang-cl uses scoped /EHsc exception support and portable CPU flags")
    endif()
endfunction()

function(hulk_disable_compiler_launchers_in_subtree directory)
    # CMAKE_<LANG>_COMPILER_LAUNCHER can be inherited from the cache by nested
    # project() calls. Clear target properties recursively as a second guarantee
    # for every target created below the pinned DiligentCore directory.
    get_property(_hulk_targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _hulk_targets)
        get_target_property(_hulk_imported "${_target}" IMPORTED)
        if(NOT _hulk_imported)
            set_property(TARGET "${_target}" PROPERTY C_COMPILER_LAUNCHER "")
            set_property(TARGET "${_target}" PROPERTY CXX_COMPILER_LAUNCHER "")
        endif()
    endforeach()
    get_property(_hulk_subdirectories DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(_subdirectory IN LISTS _hulk_subdirectories)
        hulk_disable_compiler_launchers_in_subtree("${_subdirectory}")
    endforeach()
endfunction()

function(hulk_configure_diligent_cpu_isa)
    if(NOT TARGET Diligent-BuildSettings OR NOT TARGET Diligent-GraphicsEngineVk-static)
        message(FATAL_ERROR "Diligent Vulkan CPU policy requires the pinned static Vulkan backend")
    endif()

    # CMAKE_CXX_COMPILER_LAUNCHER is temporarily cleared before adding the
    # entire DiligentCore tree (including nested SPIRV dependencies). Verify
    # its principal graphics target did not inherit a compiler launcher.
    if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        if(NOT TARGET Diligent-GraphicsAccessories)
            message(FATAL_ERROR "Pinned Diligent GraphicsAccessories target is missing")
        endif()
        get_target_property(_hulk_accessories_launcher
            Diligent-GraphicsAccessories CXX_COMPILER_LAUNCHER)
        if(_hulk_accessories_launcher)
            message(FATAL_ERROR
                "Diligent GraphicsAccessories inherited a compiler launcher; direct clang-cl is required")
        endif()
        message(STATUS "DiligentCore subtree: compiler launcher disabled; direct clang-cl")
    endif()
    # Check all native Diligent and SPIR-V compilation targets, not only
    # GraphicsAccessories. A future upstream subproject or CMake refactor must
    # not silently reintroduce a compiler launcher on any part of this graph.
    foreach(_target IN ITEMS
        Diligent-GraphicsAccessories
        Diligent-Common
        Diligent-GraphicsEngineVk-static
        Diligent-Win32Platform
        Diligent-BasicPlatform
        SPIRV-Tools-static
        SPIRV-Tools-opt
        spirv-cross-core
        spirv-cross-glsl
        Diligent-ShaderTools)
        if(TARGET ${_target})
            foreach(_language IN ITEMS C CXX)
                get_target_property(_diligent_launcher
                    ${_target} ${_language}_COMPILER_LAUNCHER)
                if(NOT "${_diligent_launcher}" STREQUAL "" AND
                   NOT "${_diligent_launcher}" MATCHES "NOTFOUND$")
                    message(FATAL_ERROR
                        "Diligent target ${_target} inherited ${_language} compiler launcher: ${_diligent_launcher}")
                endif()
            endforeach()
        endif()
    endforeach()
    # SPIRV-Cross is a separate third-party project and does not consume
    # Diligent-BuildSettings. Its core and GLSL sources contain real throw
    # statements (CompilerError); clang-cl otherwise compiles them with
    # exceptions disabled. Keep exception support local to those two static
    # libraries and verify the target property before generating Ninja files.
    if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        if(NOT TARGET spirv-cross-core)
            message(FATAL_ERROR "Pinned Diligent Vulkan requires SPIRV-Cross core")
        endif()
        target_compile_options(spirv-cross-core PRIVATE /EHsc)
        get_target_property(_hulk_spirv_core_exception_options
            spirv-cross-core COMPILE_OPTIONS)
        if(NOT "${_hulk_spirv_core_exception_options}" MATCHES "/EHsc")
            message(FATAL_ERROR
                "SPIRV-Cross core must compile with /EHsc under clang-cl")
        endif()
        # The release graph deliberately disables GLSL support; only apply
        # this option when that optional upstream target is actually present.
        if(TARGET spirv-cross-glsl)
            target_compile_options(spirv-cross-glsl PRIVATE /EHsc)
            get_target_property(_hulk_spirv_glsl_exception_options
                spirv-cross-glsl COMPILE_OPTIONS)
            if(NOT "${_hulk_spirv_glsl_exception_options}" MATCHES "/EHsc")
                message(FATAL_ERROR
                    "SPIRV-Cross GLSL target must compile with /EHsc under clang-cl")
            endif()
        endif()
        message(STATUS "SPIRV-Cross clang-cl targets: /EHsc enabled (target-scoped)")
    endif()

    # BasicFileSystem.cpp has native C++ exception paths; reject a graph
    # where clang-cl's /EHsc exception mode failed to propagate.
    get_target_property(_hulk_diligent_exception_options
        Diligent-BuildSettings INTERFACE_COMPILE_OPTIONS)
    if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND
       NOT "${_hulk_diligent_exception_options}" MATCHES "/EHsc")
        message(FATAL_ERROR
            "DiligentCore clang-cl target graph must enable /EHsc; BasicPlatform contains C++ exception paths")
    endif()
    get_target_property(_hulk_diligent_options Diligent-BuildSettings INTERFACE_COMPILE_OPTIONS)
    if(_hulk_diligent_options AND NOT _hulk_diligent_options MATCHES "NOTFOUND$")
        # Diligent stores its Release switches inside a generator expression,
        # e.g. "$<$<NOT:$<CONFIG:Debug>>:-Wno-unused-variable;-mavx2>".
        # list(REMOVE_ITEM) cannot remove a token nested inside that single
        # expression, so AVX2 leaked to every dependent Diligent translation
        # unit even though the old cleanup appeared to remove it.
        string(REPLACE "-mavx2" "" _hulk_diligent_options "${_hulk_diligent_options}")
        string(REPLACE "/arch:AVX2" "" _hulk_diligent_options "${_hulk_diligent_options}")
        set_property(TARGET Diligent-BuildSettings PROPERTY INTERFACE_COMPILE_OPTIONS
            "${_hulk_diligent_options}")
    endif()
    if(NOT HULK_NATIVE_AVX2)
        get_target_property(_hulk_diligent_portable_options
            Diligent-BuildSettings INTERFACE_COMPILE_OPTIONS)
        if(_hulk_diligent_portable_options MATCHES "-mavx2|/arch:AVX2")
            message(FATAL_ERROR
                "DiligentCore still propagates AVX2 through INTERFACE_COMPILE_OPTIONS")
        endif()
    endif()
    if(HULK_NATIVE_AVX2)
        # clang-cl reports MSVC as its frontend but uses Clang's CPU feature
        # switches. Prefer -mavx2 before the MSVC fallback, so /arch:AVX2
        # never leaks into unrelated clang-cl translation units.
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE -mavx2)
            if(TARGET Diligent-Common)
                target_compile_options(Diligent-Common PRIVATE -mavx2)
            endif()
        elseif(MSVC)
            target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE /arch:AVX2)
            if(TARGET Diligent-Common)
                target_compile_options(Diligent-Common PRIVATE /arch:AVX2)
            endif()
        else()
            message(FATAL_ERROR "HULK_NATIVE_AVX2 is unsupported by this compiler")
        endif()
        message(WARNING "Diligent Vulkan AVX2 enabled; only Diligent Vulkan/Common objects require AVX2")
    else()
        message(STATUS "Diligent Vulkan uses portable CPU baseline (AVX2 disabled)")
    endif()
endfunction()

# Bootstrap only the pinned SDK/tool in the SAME binary tree used by the
# final game. Its target names and object paths are identical to the
# generated glue's add_subdirectory(REXSDK_DIR rexglue-sdk).
option(HULK_SDK_BOOTSTRAP_ONLY "Prepare Codegen in the final game Ninja graph" OFF)
if(HULK_SDK_BOOTSTRAP_ONLY)
    if(NOT WIN32 OR NOT REXSDK_DIR OR NOT EXISTS "${REXSDK_DIR}/RECOMP.md")
        message(FATAL_ERROR "SDK bootstrap requires the pinned Windows source SDK")
    endif()
    add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/hulk-bootstrap-codegen.txt"
        CONTENT "$<TARGET_FILE:rexglue>")
    return()
endif()

# Explicit, local-only native FMOD Ex compatibility executable. No vendor
# DLL/header is downloaded, packaged, or required by the normal Release.
set(HULK_FMOD_EX_SDK_INCLUDE_DIR "" CACHE PATH
    "Legally obtained matching legacy FMOD Ex Windows x64 SDK header directory")
if(HULK_FMOD_EX_SDK_INCLUDE_DIR)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "FMOD Ex compatibility executable requires Windows x64")
    endif()
    if(NOT EXISTS "${HULK_FMOD_EX_SDK_INCLUDE_DIR}/fmod.h" OR
       NOT EXISTS "${HULK_FMOD_EX_SDK_INCLUDE_DIR}/fmod_event.h")
        message(FATAL_ERROR "Both legacy FMOD Ex SDK headers are required")
    endif()
    add_executable(hulk_fmod_ex_probe EXCLUDE_FROM_ALL ../ci/eor_fmod_ex_host_probe.cpp)
    target_include_directories(hulk_fmod_ex_probe PRIVATE "${HULK_FMOD_EX_SDK_INCLUDE_DIR}")
    target_compile_definitions(hulk_fmod_ex_probe PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MINGW)
        target_link_options(hulk_fmod_ex_probe PRIVATE -municode)
    endif()
endif()

# Sources
set(INCREDIBLEHULK_SOURCES
    src/main.cpp
    src/crash_report.cpp
    src/native_gpu_autodiag.cpp
    # Existing game-side input/window hooks; no separate launcher is built.
    src/launcher/input_hook.cpp
    src/launcher/native_input_win.cpp
    src/launcher/return_to_launcher.cpp
    src/launcher/game_window.cpp
)

# Real host-side services: compiled once as a native static library.
# No SDK include directories, generated PPC, GPU plugin or guest runtime
# link dependencies are inherited by these translation units.
find_package(Threads REQUIRED)
add_library(hulk_native_core STATIC
    src/launcher/native_input_map.cpp
    src/launcher/native_camera_direct.cpp
    src/native_game_data_root_store.cpp
    src/assets_locator.cpp
    src/eor_havok_packfile.cpp
    src/eor_havok_native_heap.cpp
    src/eor_havok_native_backend.cpp
    src/eor_havok_native_packfile_image.cpp
    src/eor_havok_native_object_sidecars.cpp
    src/eor_havok_native_memory_context.cpp
    src/eor_havok_native_thread_memory.cpp
    src/eor_havok_native_job_queue.cpp
    src/eor_havok_native_finish_dispatch.cpp
    src/eor_havok_native_job_pop_dispatch.cpp
    src/eor_havok_solver_export.cpp
    src/eor_havok_native_dynamic_job_batch.cpp
    src/eor_havok_motion_accumulator.cpp
    src/eor_frame_scheduler.cpp
    src/eor_native_lod.cpp
    src/native_pc_options_store.cpp
    src/native_pc_save_path.cpp
    src/native_pc_save_format.cpp
    src/native_pc_achievement_store.cpp
    src/eor_dataset_deflate.cpp
    src/eor_dataset_document.cpp
    src/eor_bruce_breakable_quickdata.cpp
    src/eor_dataset_reference_list.cpp
    src/eor_havok_dataset_entry.cpp
    src/eor_havok_dataset_ingest.cpp
    src/eor_dataset_group_codec.cpp
    src/eor_spirv_bank.cpp
    src/eor_spirv_texture_bindings.cpp
)
target_include_directories(hulk_native_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
# The recovered Havok helper contains explicit PowerPC FP contracts:
# std::fma for fnmsubs and VMADD operations, with ordinary products kept at
# their original rounding boundaries. Disable implicit contraction so only
# the source-level std::fma operations are fused. Keep this setting local.
if(MSVC)
    # MSVC and clang-cl both use the MSVC driver flag; clang-cl does not
    # accept the GCC-style -ffp-contract option.
    set_source_files_properties(src/eor_havok_motion_accumulator.cpp PROPERTIES
        COMPILE_OPTIONS "/fp:strict")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(src/eor_havok_motion_accumulator.cpp PROPERTIES
        COMPILE_OPTIONS "-ffp-contract=off")
endif()
target_link_libraries(hulk_native_core PUBLIC Threads::Threads)
# These libraries contain only native Win32/Vulkan host services and resource
# parsers. Enable C++ exception handling on the host targets themselves; the
# generated USA PPC target is a separate SDK target and keeps its guest flags.
function(hulk_enable_native_host_exceptions target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHsc)
    else()
        target_compile_options(${target} PRIVATE -fexceptions)
    endif()
endfunction()

function(hulk_add_eor_native_mesh_upload_backend_target)
    if(TARGET hulk_eor_native_mesh_upload_backend)
        return()
    endif()
    # The immutable Vulkan buffer backend is shared by the original IND/ARC
    # runtime and optional converted-HPK cache. Compile it once so all
    # NativePC resource providers use the same logical-handle owner.
    add_library(hulk_eor_native_mesh_upload_backend STATIC
        src/eor_diligent_mesh_buffers.cpp)
    target_include_directories(hulk_eor_native_mesh_upload_backend PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_mesh_upload_backend PUBLIC
        hulk_native_core
        Diligent-GraphicsEngineVkInterface Diligent-Common
        PRIVATE volk::volk Vulkan::Headers)
    hulk_enable_native_host_exceptions(hulk_eor_native_mesh_upload_backend)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_mesh_upload_backend PRIVATE
            NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()


hulk_enable_native_host_exceptions(hulk_native_core)

# Original FEV/FSB3 readers and XAudio2 voices form a transitional console-
# audio adapter. Keep the complete source/archive path out of native core.
function(hulk_add_xbox_audio_compat)
    if(TARGET hulk_xbox_audio_compat)
        return()
    endif()
    add_library(hulk_xbox_audio_compat STATIC
        src/eor_fmod_project.cpp
        src/eor_fmod_catalog.cpp)
    target_include_directories(hulk_xbox_audio_compat PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_xbox_audio_compat PUBLIC hulk_original_archive_compat)
    hulk_enable_native_host_exceptions(hulk_xbox_audio_compat)
    if(WIN32)
        target_sources(hulk_xbox_audio_compat PRIVATE src/eor_native_audio_xaudio2.cpp)
        target_compile_definitions(hulk_xbox_audio_compat PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        target_link_libraries(hulk_xbox_audio_compat PRIVATE xaudio2 mfplat mfuuid wmcodecdspuuid)
    endif()
    if(HULK_ENABLE_XMA_COMPAT_DECODER)
        if(NOT WIN32)
            message(FATAL_ERROR "The FSB3/XMA compatibility decoder is Windows-only")
        endif()
        target_sources(hulk_xbox_audio_compat PRIVATE src/eor_fsb3_xma.cpp)
    else()
        target_sources(hulk_xbox_audio_compat PRIVATE src/eor_fsb3_xma_stub.cpp)
    endif()
endfunction()
# Guest address-space translation and XEX source-capture state are not native
# host services. Keep them in a separate transitional compatibility adapter.
function(hulk_add_xex_compat_core)
    if(TARGET hulk_xex_compat_core)
        return()
    endif()
    add_library(hulk_xex_compat_core STATIC
        src/eor_guest_memory.cpp
        src/eor_xex_runtime_mode.cpp
    )
    target_include_directories(hulk_xex_compat_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
    hulk_enable_native_host_exceptions(hulk_xex_compat_core)
    if(WIN32)
        target_compile_definitions(hulk_xex_compat_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()
if(HULK_BUILD_XEX_COMPAT_CORE)
    hulk_add_xex_compat_core()
endif()

if(WIN32)
    # Native PC output accepts decoded PCM only; archive-backed FEV/FSB3/XMA
    # remains isolated in hulk_xbox_audio_compat.
    target_compile_definitions(hulk_native_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_sources(hulk_native_core PRIVATE src/eor_native_pcm_audio_xaudio2.cpp)
    target_link_libraries(hulk_native_core PUBLIC shell32 ole32 comdlg32 bcrypt xaudio2)
endif()

# Keep the single already-existing physical Vulkan host in one native
# library. The very same target can be compiled independently of the XEX,
# ReXGlue runtime and NativeX. No substitute renderer or second game EXE.
function(hulk_add_eor_vulkan_host_target)
    add_library(hulk_eor_win32_vulkan_host STATIC
        src/eor_win32_vulkan_host.cpp
        src/eor_vulkan_color_transfer.cpp
        src/eor_native_pc_win32_window.cpp)
    hulk_enable_native_host_exceptions(hulk_eor_win32_vulkan_host)
    target_compile_definitions(hulk_eor_win32_vulkan_host PUBLIC
        NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_include_directories(hulk_eor_win32_vulkan_host PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_win32_vulkan_host PUBLIC
        Diligent-GraphicsEngineVk-static Diligent-GraphicsEngineVkInterface
        Diligent-Common user32 PRIVATE volk::volk Vulkan::Headers)
endfunction()

# Converted NativePC packages have their own resource dependency graph.
# This target is intentionally independent from XDK Draw capture and Xenos
# texture decoding: models.hpk/textures.hpk are already normalized host data.
# The legacy EoR renderer links this same library transitively, so geometry
# and package objects are compiled once and shared without duplicate symbols.
function(hulk_add_eor_native_pc_resources_target)
    if(TARGET hulk_eor_native_pc_resources)
        return()
    endif()
    add_library(hulk_eor_native_pc_resources STATIC
        src/eor_model_resource.cpp
        src/eor_model_surfaces.cpp
        src/eor_native_mesh_geometry.cpp
        src/eor_native_attributes.cpp
        src/eor_native_mesh_upload.cpp
        src/eor_original_model_upload.cpp
        src/eor_native_world_stream.cpp
        src/eor_native_pc_package.cpp
        src/eor_native_pc_texture_package.cpp)
    target_include_directories(hulk_eor_native_pc_resources PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_pc_resources PUBLIC hulk_native_core)
    hulk_enable_native_host_exceptions(hulk_eor_native_pc_resources)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_pc_resources PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

# Private, offline-only original USA archive conversion. This is the only
# target that compiles the Xenos tiled-source decoder: it runs while producing
# models.hpk/textures.hpk and is never linked into the NativePC game.
# Direct original USA IND/ARC model streaming for the NativePC host.
# This adapter uses only the authenticated host file reader and existing
# native geometry decoder. It does not link XDK/Xenos command capture or
# the transitional original texture uploader.
function(hulk_add_eor_native_pc_archive_source_target)
    if(TARGET hulk_eor_native_pc_archive_source)
        return()
    endif()
    hulk_add_eor_native_pc_resources_target()
    add_library(hulk_eor_native_pc_archive_source STATIC
        src/eor_archive.cpp
        src/eor_usa_index.cpp
        src/eor_model_material_refs.cpp
        src/eor_model_surface_materials.cpp
        src/eor_original_model_assets.cpp
        src/eor_native_archive_source.cpp
        src/eor_original_texture_assets.cpp
        src/eor_original_texture_usa.cpp
        src/eor_original_texture_archive_streams.cpp
        src/eor_original_texture_streams.cpp
        src/eor_original_texture_mip_ranges.cpp
        src/eor_original_texture_gpu_layout.cpp
        src/eor_xenos_texture_mips.cpp
        src/eor_native_pc_original_texture_source.cpp
        src/eor_native_dataset_archive.cpp
        src/eor_native_dataset_reference_resolver.cpp
        src/eor_original_class_catalog.cpp)
    target_include_directories(hulk_eor_native_pc_archive_source PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_pc_archive_source PUBLIC
        hulk_eor_native_pc_resources hulk_native_core)
    hulk_enable_native_host_exceptions(hulk_eor_native_pc_archive_source)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_pc_archive_source PRIVATE
            NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

function(hulk_add_eor_native_asset_conversion_target)
    if(TARGET hulk_eor_native_asset_conversion)
        return()
    endif()
    hulk_add_eor_native_pc_resources_target()
    add_library(hulk_eor_native_asset_conversion STATIC
        src/eor_archive.cpp
        src/eor_usa_index.cpp
        src/eor_original_virtual_shader_identity.cpp
        src/eor_model_material_refs.cpp
        src/eor_model_surface_materials.cpp
        src/eor_original_model_assets.cpp
        src/eor_original_texture_assets.cpp
        src/eor_original_texture_archive_streams.cpp
        src/eor_original_texture_usa.cpp
        src/eor_original_texture_streams.cpp
        src/eor_original_texture_mip_ranges.cpp
        src/eor_original_texture_gpu_layout.cpp
        src/eor_xenos_texture_mips.cpp)
    target_include_directories(hulk_eor_native_asset_conversion PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_asset_conversion PUBLIC
        hulk_eor_native_pc_resources hulk_native_core)
    hulk_enable_native_host_exceptions(hulk_eor_native_asset_conversion)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_asset_conversion PRIVATE
            NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

# The production game and isolated host build use the very same native
# archive/geometry/shader library. SDK target settings stay on the adapter.
function(hulk_add_eor_native_resources_target)
    if(TARGET hulk_eor_native_resources)
        return()
    endif()
    find_package(Threads REQUIRED)
    hulk_add_eor_native_pc_resources_target()
    add_library(hulk_eor_native_resources STATIC
        src/eor_verified_sampler_bindings.cpp
        src/eor_original_texture_streams.cpp
        src/eor_original_texture_mip_ranges.cpp
        src/eor_original_texture_gpu_layout.cpp
        src/eor_source_mip_resolver.cpp
        src/eor_xenos_texture_mips.cpp
        src/eor_font_pack.cpp
        src/eor_native_font_geometry.cpp
        src/eor_motion_vectors.cpp
        src/eor_native_raster.cpp
        src/eor_native_frame.cpp
        src/eor_original_virtual_shader_identity.cpp
        src/eor_native_shader_constants.cpp
        src/eor_aot_draw_bridge.cpp
        src/eor_native_draw_geometry.cpp
        src/eor_xdk_draw_capture.cpp
        src/eor_ui_original_dds.cpp)
    target_include_directories(hulk_eor_native_resources PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_resources PUBLIC
        hulk_native_core hulk_eor_native_pc_resources Threads::Threads)
    hulk_enable_native_host_exceptions(hulk_eor_native_resources)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_resources PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

# Original IND/ARC is the canonical NativePC game-data source. This
# target contains native index/archive parsers and verified Xenos asset
# decoders only; it does not contain an Xbox OS, GPU command processor,
# guest memory, PPC execution, or emulation runtime.
function(hulk_add_original_archive_compat)
    if(TARGET hulk_original_archive_compat)
        return()
    endif()
    if(NOT TARGET hulk_eor_native_resources)
        message(FATAL_ERROR "Original archive adapter requires native resource decoders")
    endif()
    add_library(hulk_original_archive_compat STATIC
        src/eor_archive.cpp
        src/eor_usa_index.cpp
        src/eor_model_material_refs.cpp
        src/eor_model_surface_materials.cpp
        src/eor_original_model_assets.cpp
        src/eor_original_texture_assets.cpp
        src/eor_original_texture_archive_streams.cpp
        src/eor_original_texture_usa.cpp
        src/eor_havok_archive_compat.cpp
        src/eor_native_archive_source.cpp
        src/eor_ui_asset_catalog.cpp
        src/eor_ui_original_archive_loader.cpp)
    target_include_directories(hulk_original_archive_compat PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_original_archive_compat PUBLIC hulk_eor_native_resources)
    hulk_enable_native_host_exceptions(hulk_original_archive_compat)
    if(WIN32)
        target_compile_definitions(hulk_original_archive_compat PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

# Diligent and the physical Windows host are the native GPU dependencies;
# only the game-side adapter links NativeX. Keep all rendering code here
# in both production and standalone host modes.
function(hulk_add_eor_native_gpu_target)
    # Production resource path is the original INDEX.IND + ARC family.
    # Converted HPK/DDS caches are kept out of this target entirely.
    if(NOT TARGET hulk_eor_native_resources)
        hulk_add_eor_native_resources_target()
    endif()
    hulk_add_original_archive_compat()
    hulk_add_eor_native_mesh_upload_backend_target()
    add_library(hulk_eor_native_gpu STATIC
        src/eor_diligent_scene_targets.cpp
        src/eor_diligent_texture.cpp
        src/eor_diligent_native_transfer.cpp
        src/eor_diligent_material_textures.cpp
        src/eor_diligent_spirv_shaders.cpp
        src/eor_diligent_original_pipeline.cpp
        src/eor_diligent_aot_backend.cpp
        src/eor_diligent_backend_materials.cpp
        src/eor_diligent_backend_timeline.cpp
        src/eor_diligent_runtime_texture_upload.cpp
        src/eor_diligent_xenos_textures.cpp
        src/eor_diligent_original_texture_residency.cpp
        src/eor_native_archive_game_data.cpp)
    target_include_directories(hulk_eor_native_gpu PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_gpu PUBLIC
        hulk_eor_native_mesh_upload_backend
        hulk_eor_native_resources hulk_native_core
        hulk_original_archive_compat
        Diligent-GraphicsEngineVkInterface Diligent-Common
        PRIVATE volk::volk Vulkan::Headers)
    hulk_enable_native_host_exceptions(hulk_eor_native_gpu)
    # The package-backed residency remains available for optional
    # preconverted caches. The default source catalog above reads the
    # original INDEX.IND, MODELS.ARC, TEXTURES.ARC and TEXSTREAMS.ARC.
    if(WIN32)
        target_sources(hulk_eor_native_gpu PRIVATE src/eor_native_frame_executor.cpp)
        target_link_libraries(hulk_eor_native_gpu PUBLIC hulk_eor_win32_vulkan_host)
        target_compile_definitions(hulk_eor_native_gpu PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

# Optional preconverted HPK/DDS cache target. This is used only by explicit
# cache/export workflows; the standard NativePC renderer never links it.
# Original indexed ARC resources are loaded through hulk_original_archive_compat
# and DiligentOriginalTextureResidency in hulk_eor_native_gpu.
function(hulk_add_eor_native_pc_gpu_target)
    if(TARGET hulk_eor_native_pc_gpu)
        return()
    endif()
    if(NOT TARGET hulk_eor_native_pc_resources)
        hulk_add_eor_native_pc_resources_target()
    endif()
    # One native game-session target owns the canonical original USA
    # INDEX.IND/ARC model+texture runtime and the complete AOT/effect/reflection/
    # sampler source package. HPK/DDS remains an optional cache provider.
    hulk_add_eor_native_pc_archive_runtime_target()
    hulk_add_eor_native_mesh_upload_backend_target()
    add_library(hulk_eor_native_pc_gpu STATIC
        src/eor_diligent_pc_texture.cpp
        src/eor_diligent_pc_dds_upload.cpp
        src/eor_diligent_pc_texture_residency.cpp
        src/eor_diligent_spirv_shaders.cpp
        src/eor_native_pc_game_data.cpp
        src/eor_native_pc_aot_shader_package.cpp
        src/eor_native_pc_game_runtime.cpp
        src/eor_native_pc_game_session.cpp)
    target_include_directories(hulk_eor_native_pc_gpu PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_pc_gpu PUBLIC
        hulk_eor_native_pc_archive_runtime
        hulk_eor_native_mesh_upload_backend
        hulk_eor_native_pc_resources hulk_native_core
        Diligent-GraphicsEngineVkInterface Diligent-Common
        PRIVATE volk::volk Vulkan::Headers)
    hulk_enable_native_host_exceptions(hulk_eor_native_pc_gpu)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_pc_gpu PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()

# Canonical original IND/ARC game-data runtime for NativePC. Unlike the
# transitional EoR capture renderer, this target contains only native archive
# readers, verified model streaming, decoded Xenos asset formats and Vulkan
# buffer/image uploads. It has no XDK Draw/Present, guest image or runtime
# pixel-capture adapter.
function(hulk_add_eor_native_pc_archive_runtime_target)
    if(TARGET hulk_eor_native_pc_archive_runtime)
        return()
    endif()
    hulk_add_eor_native_pc_archive_source_target()
    hulk_add_eor_native_mesh_upload_backend_target()
    add_library(hulk_eor_native_pc_archive_runtime STATIC
        src/eor_diligent_texture.cpp
        src/eor_diligent_xenos_textures.cpp
        src/eor_diligent_archive_texture_residency.cpp
        src/eor_native_pc_original_arc_game_runtime.cpp)
    target_include_directories(hulk_eor_native_pc_archive_runtime PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(hulk_eor_native_pc_archive_runtime PUBLIC
        hulk_eor_native_mesh_upload_backend
        hulk_eor_native_pc_archive_source
        hulk_eor_native_pc_resources
        hulk_native_core
        Diligent-GraphicsEngineVkInterface Diligent-Common
        PRIVATE volk::volk Vulkan::Headers)
    hulk_enable_native_host_exceptions(hulk_eor_native_pc_archive_runtime)
    if(WIN32)
        target_compile_definitions(hulk_eor_native_pc_archive_runtime PRIVATE
            NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endfunction()


# This is a host library build, not a second game executable or a release.
# It can be compiled and exercised without fetching any SDK or game bytes.
option(HULK_NATIVE_RESOURCE_EXPORT_ONLY
    "Build private offline native texture converter without SDK or Vulkan" OFF)
if(HULK_NATIVE_RESOURCE_EXPORT_ONLY)
    # Build-time converters consume verified USA IND/ARC/Xenos source bytes,
    # then emit normalized HPK packages. No legacy renderer/XDK Draw target is
    # constructed by this offline-only mode.
    hulk_add_eor_native_asset_conversion_target()
    enable_testing()
    add_executable(hulk_export_native_textures ../ci/eor_export_native_textures.cpp)
    target_link_libraries(hulk_export_native_textures PRIVATE
        hulk_eor_native_asset_conversion)
    target_compile_definitions(hulk_export_native_textures PRIVATE
        HULK_EXPORT_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
    add_executable(hulk_export_native_models ../ci/eor_export_native_models.cpp)
    target_link_libraries(hulk_export_native_models PRIVATE
        hulk_eor_native_asset_conversion)
    target_compile_definitions(hulk_export_native_models PRIVATE
        HULK_EXPORT_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
    add_executable(hulk_verify_native_pc_packages ../ci/eor_verify_native_pc_packages.cpp)
    target_link_libraries(hulk_verify_native_pc_packages PRIVATE
        hulk_eor_native_asset_conversion)
    if(MINGW)
        target_link_options(hulk_export_native_models PRIVATE -municode)
        target_link_options(hulk_export_native_textures PRIVATE -municode)
    endif()
    add_executable(eor_native_pc_package_test ../ci/eor_native_pc_package_test.cpp)
    target_link_libraries(eor_native_pc_package_test PRIVATE
        hulk_eor_native_pc_resources)
    if(MSVC)
        target_compile_options(eor_native_pc_package_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(eor_native_pc_package_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME eor_native_pc_package_test COMMAND eor_native_pc_package_test)
    add_executable(eor_native_pc_texture_package_test ../ci/eor_native_pc_texture_package_test.cpp)
    target_link_libraries(eor_native_pc_texture_package_test PRIVATE
        hulk_eor_native_pc_resources)
    if(MSVC)
        target_compile_options(eor_native_pc_texture_package_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(eor_native_pc_texture_package_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME eor_native_pc_texture_package_test COMMAND eor_native_pc_texture_package_test)
    add_executable(eor_native_dds_export_test ../ci/eor_native_dds_export_test.cpp)
    add_test(NAME eor_native_dds_export_test COMMAND eor_native_dds_export_test)
    add_executable(eor_original_texture_packed_uncompressed_test
        ../ci/eor_original_texture_packed_uncompressed_test.cpp)
    target_link_libraries(eor_original_texture_packed_uncompressed_test PRIVATE
        hulk_eor_native_asset_conversion)
    add_test(NAME eor_original_texture_packed_uncompressed_test
        COMMAND eor_original_texture_packed_uncompressed_test)
    return()
endif()
option(HULK_NATIVE_CORE_ONLY "Build native host services without the transitional runtime" OFF)
option(HULK_NATIVE_EOR_VULKAN_ONLY
    "Build the existing Win32 EoR/Vulkan device and swapchain without ReXGlue or NativeX" OFF)
option(HULK_NATIVE_EOR_PC_GPU_ONLY
    "Build only the NativePC Vulkan host and converted-package GPU path; exclude XDK Draw capture and guest renderer sources" OFF)
if(HULK_NATIVE_EOR_PC_GPU_ONLY AND NOT HULK_NATIVE_EOR_VULKAN_ONLY)
    message(FATAL_ERROR "HULK_NATIVE_EOR_PC_GPU_ONLY requires HULK_NATIVE_EOR_VULKAN_ONLY=ON")
endif()
if(HULK_NATIVE_EOR_VULKAN_ONLY)
    if(NOT WIN32)
        message(FATAL_ERROR "EoR Win32/Vulkan host target requires Windows")
    endif()
    # DiligentCore is the native Vulkan API backend, not a NativeX runtime.
    # Accept a standalone existing checkout; retain the old submodule only
    # as a backward-compatible source location, never as a linked renderer.
    set(HULK_NATIVE_DILIGENT_SOURCE_DIR "" CACHE PATH
        "Existing standalone DiligentCore checkout (no NativeX required)")
    set(_hulk_pinned_standalone FALSE)
    if(HULK_NATIVE_DILIGENT_SOURCE_DIR)
        set(_hulk_diligent_source "${HULK_NATIVE_DILIGENT_SOURCE_DIR}")
        set(_hulk_pinned_standalone TRUE)
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/diligent-core/CMakeLists.txt")
        set(_hulk_diligent_source "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/diligent-core")
        set(_hulk_pinned_standalone TRUE)
    else()
        message(FATAL_ERROR
            "Standalone EoR Vulkan requires DiligentCore at "
            "native_port/thirdparty/diligent-core or an explicit "
            "-DHULK_NATIVE_DILIGENT_SOURCE_DIR=...; NativeXRenderer is not an implicit dependency")
    endif()
    if(NOT EXISTS "${_hulk_diligent_source}/CMakeLists.txt")
        message(FATAL_ERROR
            "Native Vulkan requires an existing DiligentCore checkout; "
            "pass -DHULK_NATIVE_DILIGENT_SOURCE_DIR=... (NativeX is not required)")
    endif()
    if(_hulk_pinned_standalone)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        execute_process(COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_diligent_vulkan.py" "${_hulk_diligent_source}"
            RESULT_VARIABLE _hulk_diligent_patch_status)
        if(NOT _hulk_diligent_patch_status EQUAL 0)
            message(FATAL_ERROR "Pinned standalone Diligent Vulkan preparation failed")
        endif()
    endif()
    hulk_prepare_diligent_clangcl_release_flags()
    # CMake initializes CXX_COMPILER_LAUNCHER on each target when it is
    # created. Clearing one target afterwards is too narrow: Graphics and
    # nested SPIRV targets are all part of the same dependency build. Keep
    # sccache for the guest and Hulk host, but create the complete DiligentCore
    # subtree with direct clang-cl so Ninja never routes these objects through
    # the failing launcher path.
    set(_hulk_parent_c_launcher "${CMAKE_C_COMPILER_LAUNCHER}")
    set(_hulk_parent_cxx_launcher "${CMAKE_CXX_COMPILER_LAUNCHER}")
    # Save and clear the cache as well as the normal directory variables.
    # The pinned DiligentCore has a nested project() call; clearing only the
    # normal variable can leave the cached sccache launcher visible there.
    set(CMAKE_C_COMPILER_LAUNCHER "" CACHE STRING "DiligentCore direct compiler" FORCE)
    set(CMAKE_CXX_COMPILER_LAUNCHER "" CACHE STRING "DiligentCore direct compiler" FORCE)
    set(CMAKE_C_COMPILER_LAUNCHER "")
    set(CMAKE_CXX_COMPILER_LAUNCHER "")
    add_subdirectory("${_hulk_diligent_source}"
        "${CMAKE_CURRENT_BINARY_DIR}/hulk_native_eor_diligent")
    hulk_disable_compiler_launchers_in_subtree(
        "${CMAKE_CURRENT_BINARY_DIR}/hulk_native_eor_diligent")
    # Restore incremental sccache for XEXRecomp and native host targets outside
    # the DiligentCore source subtree.
    set(CMAKE_C_COMPILER_LAUNCHER "${_hulk_parent_c_launcher}" CACHE STRING "NativePC compiler launcher" FORCE)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${_hulk_parent_cxx_launcher}" CACHE STRING "NativePC compiler launcher" FORCE)
    set(CMAKE_C_COMPILER_LAUNCHER "${_hulk_parent_c_launcher}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${_hulk_parent_cxx_launcher}")
    unset(_hulk_parent_c_launcher)
    unset(_hulk_parent_cxx_launcher)
    hulk_configure_diligent_cpu_isa()
    hulk_add_eor_vulkan_host_target()
    if(_hulk_pinned_standalone)
        target_compile_definitions(hulk_eor_win32_vulkan_host PRIVATE HULK_DILIGENT_PRESENT_RESULT=1)
    endif()
    if(HULK_NATIVE_EOR_PC_GPU_ONLY)
        # This graph is the zero-guest NativePC resource/runtime foundation.
        # Both the optional HPK cache path and the canonical original IND/ARC
        # runtime are built without constructing the XDK Draw/Present graph.
        message(STATUS "Hulk NativePC PC-GPU-only graph: original IND/ARC + optional HPK cache; no XEX guest, XDK capture, or ReXGlue")
        hulk_add_eor_native_pc_gpu_target()
        hulk_add_eor_native_pc_archive_runtime_target()
        if(BUILD_TESTING)
            enable_testing()
            foreach(_native_test IN ITEMS
                eor_havok_packfile_test
                eor_havok_dataset_entry_test
                eor_havok_native_object_sidecars_test
                eor_native_havok_heap_test
                eor_native_havok_backend_test
                eor_native_havok_packfile_image_test
                eor_native_havok_scheduler_test
                eor_native_havok_fixed_provider_test
                eor_native_havok_thread_memory_test
                eor_native_havok_motion_accumulator_test
                eor_native_havok_job_queue_test
                eor_native_havok_worker_context_test
                eor_native_havok_solver_export_test
                eor_bruce_breakable_quickdata_test)
                add_executable(${_native_test} EXCLUDE_FROM_ALL
                    "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_native_test}.cpp")
                target_link_libraries(${_native_test} PRIVATE hulk_native_core)
                hulk_enable_native_host_exceptions(${_native_test})
                if(MSVC)
                    target_compile_options(${_native_test} PRIVATE /UNDEBUG)
                else()
                    target_compile_options(${_native_test} PRIVATE -UNDEBUG)
                endif()
                add_test(NAME ${_native_test} COMMAND ${_native_test})
            endforeach()
            add_executable(eor_native_pc_game_data_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_game_data_test.cpp")
            target_link_libraries(eor_native_pc_game_data_test PRIVATE
                hulk_eor_native_pc_gpu)
            hulk_enable_native_host_exceptions(eor_native_pc_game_data_test)
            if(MSVC)
                target_compile_options(eor_native_pc_game_data_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_pc_game_data_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_pc_game_data_test COMMAND eor_native_pc_game_data_test)
            add_executable(eor_native_pc_game_runtime_link_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_game_runtime_link_test.cpp")
            target_link_libraries(eor_native_pc_game_runtime_link_test PRIVATE
                hulk_eor_native_pc_gpu)
            hulk_enable_native_host_exceptions(eor_native_pc_game_runtime_link_test)
            add_test(NAME eor_native_pc_game_runtime_link_test
                COMMAND eor_native_pc_game_runtime_link_test)
            # Archive parsing remains a separately linked research/test
            # dependency. It is never linked through the NativePC runtime GPU
            # library or the eventual standalone application.
            hulk_add_eor_native_pc_archive_source_target()
            add_executable(eor_native_pc_archive_source_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_archive_source_test.cpp")
            target_link_libraries(eor_native_pc_archive_source_test PRIVATE
                hulk_eor_native_pc_archive_source)
            hulk_enable_native_host_exceptions(eor_native_pc_archive_source_test)
            if(MSVC)
                target_compile_options(eor_native_pc_archive_source_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_pc_archive_source_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_pc_archive_source_test COMMAND eor_native_pc_archive_source_test)
            add_executable(eor_native_dataset_reference_resolver_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_dataset_reference_resolver_test.cpp")
            target_link_libraries(eor_native_dataset_reference_resolver_test PRIVATE
                hulk_eor_native_pc_archive_source)
            hulk_enable_native_host_exceptions(eor_native_dataset_reference_resolver_test)
            if(MSVC)
                target_compile_options(eor_native_dataset_reference_resolver_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_dataset_reference_resolver_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_dataset_reference_resolver_test
                COMMAND eor_native_dataset_reference_resolver_test)
            add_executable(eor_native_original_class_catalog_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_original_class_catalog_test.cpp")
            target_link_libraries(eor_native_original_class_catalog_test PRIVATE
                hulk_eor_native_pc_archive_source)
            hulk_enable_native_host_exceptions(eor_native_original_class_catalog_test)
            if(MSVC)
                target_compile_options(eor_native_original_class_catalog_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_original_class_catalog_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_original_class_catalog_test
                COMMAND eor_native_original_class_catalog_test)
            add_executable(eor_native_pc_texture_source_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_texture_source_test.cpp")
            target_link_libraries(eor_native_pc_texture_source_test PRIVATE
                hulk_eor_native_pc_archive_source)
            hulk_enable_native_host_exceptions(eor_native_pc_texture_source_test)
            if(MSVC)
                target_compile_options(eor_native_pc_texture_source_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_pc_texture_source_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_pc_texture_source_test COMMAND eor_native_pc_texture_source_test)
            add_executable(eor_native_pc_original_arc_runtime_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_original_arc_runtime_test.cpp")
            target_link_libraries(eor_native_pc_original_arc_runtime_test PRIVATE
                hulk_eor_native_pc_archive_runtime)
            hulk_enable_native_host_exceptions(eor_native_pc_original_arc_runtime_test)
            if(MSVC)
                target_compile_options(eor_native_pc_original_arc_runtime_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_pc_original_arc_runtime_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_pc_original_arc_runtime_test
                COMMAND eor_native_pc_original_arc_runtime_test)
            add_executable(eor_native_pc_aot_shader_bank_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_aot_shader_bank_test.cpp")
            target_link_libraries(eor_native_pc_aot_shader_bank_test PRIVATE
                hulk_eor_native_pc_gpu)
            hulk_enable_native_host_exceptions(eor_native_pc_aot_shader_bank_test)
            if(MSVC)
                target_compile_options(eor_native_pc_aot_shader_bank_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_pc_aot_shader_bank_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_pc_aot_shader_bank_test COMMAND eor_native_pc_aot_shader_bank_test)
            add_executable(eor_native_pc_achievement_store_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_achievement_store_test.cpp")
            target_link_libraries(eor_native_pc_achievement_store_test PRIVATE hulk_native_core)
            hulk_enable_native_host_exceptions(eor_native_pc_achievement_store_test)
            if(MSVC)
                target_compile_options(eor_native_pc_achievement_store_test PRIVATE /UNDEBUG)
            else()
                target_compile_options(eor_native_pc_achievement_store_test PRIVATE -UNDEBUG)
            endif()
            add_test(NAME eor_native_pc_achievement_store_test COMMAND eor_native_pc_achievement_store_test)

            # Exercise the actual NativePC-only streaming and scene contracts
            # in this zero-Xbox graph. These tests intentionally consume only
            # host-side data and fake GPU ownership; they do not require XDK,
            # XEXRecomp, NativeX, guest memory, or a live game capture.
            foreach(_nativepc_test IN ITEMS
                eor_native_lod_test
                eor_native_scene_submission_test
                eor_native_world_stream_test)
                add_executable(${_nativepc_test}
                    "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_nativepc_test}.cpp")
                if(_nativepc_test STREQUAL "eor_native_world_stream_test")
                    target_link_libraries(${_nativepc_test} PRIVATE
                        hulk_eor_native_pc_resources)
                else()
                    target_link_libraries(${_nativepc_test} PRIVATE hulk_native_core)
                endif()
                hulk_enable_native_host_exceptions(${_nativepc_test})
                if(MSVC)
                    target_compile_options(${_nativepc_test} PRIVATE /UNDEBUG)
                else()
                    target_compile_options(${_nativepc_test} PRIVATE -UNDEBUG)
                endif()
                add_test(NAME ${_nativepc_test} COMMAND ${_nativepc_test})
            endforeach()

            # The standalone Win32 HWND owner is part of the Windows-native
            # window/input layer. Its smoke test exercises DPI-aware physical
            # client sizing, keyboard/mouse state, fullscreen and teardown on
            # the real Windows window manager.
            if(WIN32)
                add_executable(eor_native_pc_win32_window_test
                    "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_win32_window_test.cpp")
                target_link_libraries(eor_native_pc_win32_window_test PRIVATE
                    hulk_eor_win32_vulkan_host user32)
                hulk_enable_native_host_exceptions(eor_native_pc_win32_window_test)
                if(MSVC)
                    target_compile_options(eor_native_pc_win32_window_test PRIVATE /UNDEBUG)
                else()
                    target_compile_options(eor_native_pc_win32_window_test PRIVATE -UNDEBUG)
                endif()
                add_test(NAME eor_native_pc_win32_window_test
                    COMMAND eor_native_pc_win32_window_test)
            endif()
        endif()
        return()
    endif()
    # Original EoR archives, models, materials, LOD, image decoding,
    # ShaderEffects, SPIR-V bank, source Draw and render-target chronology.
    # Every source is the SAME file used in the current game executable,
    # compiled without a generated PPC table, ReXGlue or NativeX.
    hulk_add_eor_native_resources_target()
    if(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT OR HULK_BUILD_XBOX_AUDIO_COMPAT)
        hulk_add_original_archive_compat()
    endif()
    if(HULK_BUILD_XBOX_AUDIO_COMPAT)
        hulk_add_xbox_audio_compat()
    endif()
    # Compile the actual production EoR DrawIndexed, SPIR-V/PSO, textures,
    # model buffers and intermediate Resolve pipeline without any guest runtime.
    hulk_add_eor_native_gpu_target()
    # The GPU readback executable links the SAME production renderer library.
    # It is a validation harness, not an alternate renderer or game executable.
    # The authenticated private shader banks are supplied only at test time.
    # The optional capture/replay pixel fixture needs the original IND/ARC
    # compatibility reader, but compiling the production Vulkan renderer
    # must not pull that legacy source adapter into a native-only build.
    if(TARGET hulk_original_archive_compat)
        add_executable(hulk_cloud_vulkan_pixel_test EXCLUDE_FROM_ALL
            tests/eor_vulkan_original_ui_test.cpp)
        target_link_libraries(hulk_cloud_vulkan_pixel_test PRIVATE
            hulk_eor_native_gpu hulk_original_archive_compat volk::volk Vulkan::Headers)
        target_compile_definitions(hulk_cloud_vulkan_pixel_test PRIVATE
            NOMINMAX WIN32_LEAN_AND_MEAN)
        hulk_enable_native_host_exceptions(hulk_cloud_vulkan_pixel_test)
    endif()
    # Source chronology regression uses the exact production target planner
    # and real XDK command-timeline validator, without creating a Vulkan device.
    add_executable(hulk_original_target_graph_test EXCLUDE_FROM_ALL
        ../ci/eor_original_target_graph_test.cpp)
    # These translation units already belong to hulk_eor_native_resources.
    # Link the production archive rather than compiling the same source files
    # again into the test executable.
    target_link_libraries(hulk_original_target_graph_test PRIVATE
        hulk_eor_native_gpu hulk_eor_native_resources hulk_native_core)
    target_include_directories(hulk_original_target_graph_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    hulk_enable_native_host_exceptions(hulk_original_target_graph_test)
    if(BUILD_TESTING)
        enable_testing()
        foreach(_native_test IN ITEMS
            eor_native_havok_heap_test
            eor_native_havok_backend_test
            eor_native_havok_packfile_image_test
            eor_native_havok_scheduler_test
            eor_native_havok_fixed_provider_test
            eor_native_havok_thread_memory_test
            eor_native_havok_motion_accumulator_test
            eor_native_havok_job_queue_test
            eor_native_havok_worker_context_test
            eor_native_havok_solver_export_test)
            add_executable(${_native_test} EXCLUDE_FROM_ALL
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_native_test}.cpp")
            target_link_libraries(${_native_test} PRIVATE hulk_native_core)
            hulk_enable_native_host_exceptions(${_native_test})
            if(MSVC)
                target_compile_options(${_native_test} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${_native_test} PRIVATE -UNDEBUG)
            endif()
            add_test(NAME ${_native_test} COMMAND ${_native_test})
        endforeach()
        add_executable(eor_aot_draw_bridge_test
            "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_aot_draw_bridge_test.cpp")
        target_link_libraries(eor_aot_draw_bridge_test PRIVATE hulk_eor_native_resources)
        hulk_enable_native_host_exceptions(eor_aot_draw_bridge_test)
        if(MSVC)
            target_compile_options(eor_aot_draw_bridge_test PRIVATE /UNDEBUG)
        else()
            target_compile_options(eor_aot_draw_bridge_test PRIVATE -UNDEBUG)
        endif()
        add_test(NAME eor_aot_draw_bridge_test COMMAND eor_aot_draw_bridge_test)
        if(WIN32)
            add_executable(eor_native_pc_win32_window_test
                "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_native_pc_win32_window_test.cpp")
            target_link_libraries(eor_native_pc_win32_window_test PRIVATE
                hulk_eor_win32_vulkan_host user32)
            hulk_enable_native_host_exceptions(eor_native_pc_win32_window_test)
            target_compile_options(eor_native_pc_win32_window_test PRIVATE /UNDEBUG)
            add_test(NAME eor_native_pc_win32_window_test
                COMMAND eor_native_pc_win32_window_test)
        endif()
    endif()
    # This target is a source regression suite. Keep all assertions enabled
    # in Release so its checks are executable rather than compiled away.
    if(MSVC)
        target_compile_options(hulk_original_target_graph_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(hulk_original_target_graph_test PRIVATE -UNDEBUG)
    endif()
    return()
endif()
if(HULK_NATIVE_CORE_ONLY)
    enable_testing()
    if(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT OR HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT_TESTS OR
       HULK_BUILD_XBOX_AUDIO_COMPAT)
        hulk_add_eor_native_resources_target()
        hulk_add_original_archive_compat()
    endif()
    if(HULK_BUILD_XBOX_AUDIO_COMPAT)
        hulk_add_xbox_audio_compat()
    endif()
    foreach(_test IN ITEMS
        native_pc_save_format_test
        native_pc_save_migration_test
        native_pc_options_store_test
        native_game_data_root_store_test
        eor_dataset_group_codec_test
        eor_dataset_deflate_test
        eor_dataset_document_test
        eor_bruce_breakable_quickdata_test
        eor_dataset_reference_list_test
        eor_havok_dataset_entry_test
        eor_native_audio_pcm_test
        eor_native_wave_cache_test
        eor_native_wave_job_test
        eor_fsb4_pcm_test
        eor_fev_waveform_test
        eor_fev_event_table_test
        eor_fev_event_effect_test
        eor_voice_options_test
        eor_event_voice_group_test
        eor_static_dsp_test
        eor_dynamic_dsp_test
        eor_fev_automation_test
        eor_fev_routes_test
        eor_fev_voice_schedule_test
        eor_fev_seek_pcm_test
        eor_fmod_update_clock_test
        eor_fmod_capture_schedule_test
        eor_fmod_start_trace_test
        eor_fmod_live_events_test
        eor_fmod_live_binding_test
        eor_fmod_live_cues_test
        eor_spatial_audio_test
        eor_fmod_live_spatial_test
        eor_fmod_live_mix_test
        eor_fmod_doppler_test
        eor_fmod_acoustics_test
        eor_reverb_route_test
        eor_room_routes_test
        eor_fmod_reverb_room_test
        eor_live_dsp_stream_test
        eor_native_present_contract_test
        eor_spirv_bank_test
        eor_native_pipeline_cache_file_test
        eor_original_archive_layout_test
        eor_game_data_root_layout_test
        eor_snapshot_budget_test
        eor_exit_confirmation_test
        eor_original_pc_menu_input_test
        eor_native_startup_test
        eor_archive_texture_retention_test
        eor_native_dds_export_test
        eor_resource_generation_test
        eor_havok_packfile_test
        eor_havok_native_object_sidecars_test
        eor_native_havok_heap_test
        eor_native_havok_backend_test
        eor_native_havok_packfile_image_test
        eor_native_havok_scheduler_test
        eor_native_havok_thread_memory_test
        eor_native_havok_worker_context_test
        eor_native_havok_solver_export_test
        eor_native_havok_job_queue_test
        eor_havok_carry_test
        eor_original_fog_test
        eor_world_request_order_test
        eor_vm_integer_ops_test
        eor_native_lod_test)
        add_executable(${_test} "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_test}.cpp")
        target_link_libraries(${_test} PRIVATE hulk_native_core)
        # These native CPU tests exercise the same checked parsers and
        # validated state transitions as production. Their negative-path
        # assertions intentionally catch std::invalid_argument and other
        # standard exceptions, so clang-cl must compile them with exceptions
        # enabled locally rather than inheriting its default no-exceptions mode.
        hulk_enable_native_host_exceptions(${_test})
        # Keep the existing assert-based regression checks active in Release.
        if(MSVC)
            target_compile_options(${_test} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${_test} PRIVATE -UNDEBUG)
        endif()
        if(_test STREQUAL "eor_native_havok_job_queue_test")
            find_package(Threads REQUIRED)
            target_link_libraries(${_test} PRIVATE Threads::Threads)
        endif()
        if(_test STREQUAL "eor_native_startup_test")
            target_sources(${_test} PRIVATE src/eor_win32_startup.cpp)
            target_compile_definitions(${_test} PRIVATE HULK_EOR_ONLY=1)
        endif()
        if(_test STREQUAL "eor_live_dsp_stream_test")
            find_package(Threads REQUIRED)
            target_link_libraries(${_test} PRIVATE Threads::Threads)
        endif()
        add_test(NAME ${_test} COMMAND ${_test})
    endforeach()
    if(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT_TESTS)
        hulk_add_eor_native_resources_target()
        hulk_add_original_archive_compat()
        foreach(_test IN ITEMS
            eor_archive_native_test
            eor_original_model_assets_test
            eor_original_texture_assets_test
            eor_model_material_refs_test
            eor_model_surface_materials_test
            eor_ui_original_dds_test)
            add_executable(${_test} "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_test}.cpp")
            target_link_libraries(${_test} PRIVATE hulk_original_archive_compat)
            if(MSVC)
                target_compile_options(${_test} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${_test} PRIVATE -UNDEBUG)
            endif()
            add_test(NAME ${_test} COMMAND ${_test})
        endforeach()
    endif()
    # Guest address-space, PPC-context and XEX runtime tests are an explicit
    # compatibility suite. They never enter the native host test graph by
    # default, and link only the isolated adapter when explicitly requested.
    if(HULK_BUILD_XEX_COMPAT_TESTS)
        hulk_add_xex_compat_core()
        find_package(Threads REQUIRED)
        foreach(_test IN ITEMS
            eor_guest_memory_range_test
            eor_native_guest_signal_service_test
            eor_xex_guest_context_view_test
            eor_xex_guest_runtime_api_test
            eor_xex_runtime_mode_test)
            add_executable(${_test} "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_test}.cpp")
            target_link_libraries(${_test} PRIVATE hulk_native_core hulk_xex_compat_core)
            if(MSVC)
                target_compile_options(${_test} PRIVATE /UNDEBUG /EHsc)
            else()
                target_compile_options(${_test} PRIVATE -UNDEBUG -fexceptions)
            endif()
            add_test(NAME ${_test} COMMAND ${_test})
        endforeach()
        if(TARGET hulk_xbox_audio_compat)
            foreach(_test IN ITEMS
                eor_fmod_project_test
                eor_fmod_catalog_test
                eor_fsb3_bank_test
                eor_fsb3_codec_test
                eor_xma_packet_stream_test
                eor_xma2_context_test)
                add_executable(${_test} "${CMAKE_CURRENT_SOURCE_DIR}/../ci/${_test}.cpp")
                target_link_libraries(${_test} PRIVATE hulk_xbox_audio_compat)
                if(MSVC)
                    target_compile_options(${_test} PRIVATE /UNDEBUG)
                else()
                    target_compile_options(${_test} PRIVATE -UNDEBUG)
                endif()
                add_test(NAME ${_test} COMMAND ${_test})
            endforeach()
            if(NOT HULK_ENABLE_XMA_COMPAT_DECODER)
                add_executable(eor_fsb3_xma_stub_test
                    "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_fsb3_xma_stub_test.cpp")
                target_link_libraries(eor_fsb3_xma_stub_test PRIVATE hulk_xbox_audio_compat)
                if(MSVC)
                    target_compile_options(eor_fsb3_xma_stub_test PRIVATE /UNDEBUG)
                else()
                    target_compile_options(eor_fsb3_xma_stub_test PRIVATE -UNDEBUG)
                endif()
                add_test(NAME eor_fsb3_xma_stub_test COMMAND eor_fsb3_xma_stub_test)
            endif()
        endif()
    endif()
    # Keep the existing Release preflight exercising the direct XEXRecomp
    # migration even while its full host/game target is not certified.
    # These are standalone, source-only ABI tests: no SDK fetch, private
    # inputs, generated PPC code or legacy renderer dependency.
    find_package(Threads REQUIRED)
    foreach(_test IN ITEMS
        event_test
        indexed_up_test
        fence_delivery_test
        query_samples_test
        test_tu1_semantics)
        set(_xex_test "hulk_xex_${_test}")
        add_executable(${_xex_test} "${CMAKE_CURRENT_SOURCE_DIR}/recompiler/tests/${_test}.cpp")
        set_target_properties(${_xex_test} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
        if(MSVC)
            target_compile_options(${_xex_test} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${_xex_test} PRIVATE -UNDEBUG)
        endif()
        if(_test STREQUAL "event_test")
            target_link_libraries(${_xex_test} PRIVATE Threads::Threads)
        endif()
        add_test(NAME ${_xex_test} COMMAND ${_xex_test})
    endforeach()
    if(WIN32)
        add_executable(eor_mpeg_mft_test "${CMAKE_CURRENT_SOURCE_DIR}/../ci/eor_mpeg_mft_test.cpp")
        target_link_libraries(eor_mpeg_mft_test PRIVATE hulk_native_core)
        add_test(NAME eor_mpeg_mft_test COMMAND eor_mpeg_mft_test)
        # A Windows Server image can omit the optional Microsoft decoder.
        # Report that as skipped, never a successful decode.
        set_tests_properties(eor_mpeg_mft_test PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    return()
endif()

option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME
    "Allow the legacy ReXGlue executable for explicit developer QA only; never a NativePC release" OFF)
if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)
    message(FATAL_ERROR
        "The unified NativePC executable is configured from native_port/recompiler and links this native_port EoR/Vulkan renderer. "
        "The remaining native_port game target is a transitional ReX runtime. "
        "Use ci/build_hulk_nativepc_direct.ps1 for NativePC; set "
        "HULK_ENABLE_TRANSITIONAL_REX_RUNTIME=ON only for explicit legacy QA.")
endif()

# Temporary generated-code and host compatibility integration. Native core
# above deliberately does not consume this package or its target settings.
hulk_add_eor_native_resources_target()
option(HULK_WITH_NATIVE_X "Compile original EoR XDK bridge and Vulkan host" ON)
option(HULK_EOR_ONLY "Link Windows game only to independent EoR Vulkan, not the compatibility renderer" ${WIN32})
if(HULK_WITH_NATIVE_X)
    # This legacy integration path explicitly opts into original IND/ARC
    # source access. NativePC resource/GPU targets do not depend on it.
    hulk_add_original_archive_compat()
    hulk_add_xbox_audio_compat()
    hulk_add_xex_compat_core()
endif()
include(generated/rexglue.cmake)

if(WIN32)
    # File details, and a manifest that makes the ANSI code page UTF-8 so accented paths work (playbook chapter 2).
    list(APPEND INCREDIBLEHULK_SOURCES src/incredible_hulk.rc src/incredible_hulk.manifest)
    add_executable(incredible_hulk WIN32 ${INCREDIBLEHULK_SOURCES})
    target_compile_definitions(incredible_hulk PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(incredible_hulk PRIVATE comdlg32 bcrypt shell32 ole32)
else()
    add_executable(incredible_hulk ${INCREDIBLEHULK_SOURCES})
endif()

target_link_libraries(incredible_hulk PRIVATE hulk_native_core hulk_eor_native_resources)
if(TARGET hulk_original_archive_compat)
    target_link_libraries(incredible_hulk PRIVATE hulk_original_archive_compat)
endif()
if(TARGET hulk_xbox_audio_compat)
    target_link_libraries(incredible_hulk PRIVATE hulk_xbox_audio_compat)
endif()
if(TARGET hulk_xex_compat_core)
    target_link_libraries(incredible_hulk PRIVATE hulk_xex_compat_core)
endif()
if(NOT HULK_EOR_ONLY)
    target_include_directories(incredible_hulk PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/dev/legacy_native_x")
endif()
# Optional, unvalidated Windows developer path: keep real guest sync,
# but avoid loading the old rasterizer DLL into the process.
option(HULK_EOR_EMBEDDED_GUEST_SYNC "Statically embed guest synchronization" OFF)
if(HULK_EOR_EMBEDDED_GUEST_SYNC)
    if(NOT WIN32 OR NOT HULK_EOR_ONLY OR NOT HULK_WITH_NATIVE_X OR NOT TARGET rexgpu-xenos)
        message(FATAL_ERROR "Embedded guest sync requires the pinned source SDK and independent Windows EoR")
    endif()
    get_target_property(_hulk_sync_type rexgpu-xenos TYPE)
    if(NOT _hulk_sync_type STREQUAL "STATIC_LIBRARY")
        message(FATAL_ERROR "Apply patch_sdk_hulk_embedded_sync.py to the pinned SDK before configure")
    endif()
    rexglue_setup_target(incredible_hulk)
    target_link_libraries(incredible_hulk PRIVATE rexgpu-xenos)
    target_compile_definitions(incredible_hulk PRIVATE HULK_EOR_EMBEDDED_GUEST_SYNC=1)
elseif(HULK_EOR_ONLY)
    # ReX remains only as the transitional guest CPU executor. The independent
    # Vulkan renderer owns all presentation; do not load the Xenos GPU plugin.
    rexglue_setup_target(incredible_hulk)
else()
    rexglue_setup_target(incredible_hulk GPU_PLUGINS xenos)
endif()

# Native Vulkan renderer integration (NativeXRenderer + validated game-specific XDK profile).
# The bridge is real, unlike the old v0.2 link-only stub: profile loading,
# dynamic call binding and Initialize() are wired in. The GPU path cannot be
# enabled until Hulk's actual XDK 6534 layouts and entrypoints are known.
if(HULK_EOR_ONLY AND NOT WIN32)
    message(FATAL_ERROR "Independent production EoR host currently requires Windows")
endif()
if(NOT HULK_EOR_ONLY)
    target_sources(incredible_hulk PRIVATE dev/legacy_native_x/pc_menu.cpp)
endif()
# Never include the expensive per-XDK-hook PPC ABI profiler in a Release
# package unless a developer opts into this separate, nondefault build mode.
option(HULK_NATIVE_GPU_HOOK_PROBE "Compile developer-only Hulk XDK hook profiler" OFF)
set(HULK_NATIVE_X_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/native_x_renderer" CACHE PATH "Full renderer source")
if(HULK_WITH_NATIVE_X)
    if(NOT REXSDK_DIR OR NOT EXISTS "${REXSDK_DIR}/RECOMP.md")
        message(FATAL_ERROR "NativeX requires the ElGuslml/rexglue-sdk recomp branch")
    endif()
    if(HULK_EOR_ONLY)
        set(HULK_NATIVE_DILIGENT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/diligent-core" CACHE PATH
            "Pinned independent DiligentCore checkout")
        if(NOT EXISTS "${HULK_NATIVE_DILIGENT_SOURCE_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "Independent EoR requires standalone DiligentCore, not NativeX")
        endif()
    elseif(NOT EXISTS "${HULK_NATIVE_X_SOURCE_DIR}/thirdparty/diligent-core/CMakeLists.txt")
        message(FATAL_ERROR "Legacy NativeX DiligentCore submodule is absent")
    endif()
    if(HULK_XDK_PM4_PROBE)
        message(FATAL_ERROR "HULK_XDK_PM4_PROBE conflicts with native dynamic hooks; use one mode at a time")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    if(WIN32 AND TARGET incredible_hulk_recomp)
        # Run after every actual codegen; the patch is idempotent and rejects
        # unsupported translated instructions without changing original audio.
        add_custom_target(hulk_fmod_start_trace_codegen
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/test_patch_hulk_fmod_start_trace.py"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/patch_hulk_fmod_start_trace.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/generated/default" "${CMAKE_CURRENT_SOURCE_DIR}/game/default.xex"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/test_patch_hulk_tu1_water_origin.py"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/test_patch_hulk_tu1_water_trajectory.py"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/test_patch_hulk_tu1_water_exit.py"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/test_patch_hulk_tu1_ledge_region.py"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/test_patch_hulk_tu1_bundle.py"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../ci/patch_hulk_tu1_bundle.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/generated/default" "${CMAKE_CURRENT_SOURCE_DIR}/game/default.xex"
            VERBATIM COMMENT "Verify original FMOD start trace and complete matched TU1 transfer bundle")
        add_dependencies(hulk_fmod_start_trace_codegen incredible_hulk_codegen)
        add_dependencies(incredible_hulk_recomp hulk_fmod_start_trace_codegen)
    endif()
    set(_hulk_hooks "${CMAKE_CURRENT_BINARY_DIR}/generated/hulk_native_x_hooks.cpp")
    add_custom_command(OUTPUT "${_hulk_hooks}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_native_x_hooks.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/native_hook_addresses.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/analysis/guest_host_mapping.csv" "${_hulk_hooks}"
            "${CMAKE_CURRENT_SOURCE_DIR}/dev/legacy_native_x/hulk_native_x_profile.ini"
            "${CMAKE_CURRENT_SOURCE_DIR}/generated/default"
        DEPENDS tools/gen_native_x_hooks.py native_hook_addresses.txt analysis/guest_host_mapping.csv
                dev/legacy_native_x/hulk_native_x_profile.ini "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp"
        VERBATIM COMMENT "Generate guest-function NativeX hook wrappers")
    if(HULK_EOR_ONLY)
        # Pinned DiligentCore is fetched directly; no NativeX checkout,
        # renderer target or upscaler is needed to configure the game.
        set(_hulk_diligent_source "${HULK_NATIVE_DILIGENT_SOURCE_DIR}")
        foreach(_option DILIGENT_NO_DIRECT3D11 DILIGENT_NO_DIRECT3D12
            DILIGENT_NO_OPENGL DILIGENT_NO_METAL DILIGENT_NO_WEBGPU
            DILIGENT_NO_ARCHIVER DILIGENT_NO_GLSLANG DILIGENT_NO_HLSL
            DILIGENT_NO_DSR DILIGENT_NO_FSR DILIGENT_NO_SUPER_RESOLUTION
            DILIGENT_NO_FORMAT_VALIDATION)
            set(${_option} ON CACHE BOOL "Hulk independent Vulkan" FORCE)
        endforeach()
        set(DILIGENT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(DILIGENT_INSTALL_CORE OFF CACHE BOOL "" FORCE)
        execute_process(COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_diligent_vulkan.py" "${_hulk_diligent_source}"
            RESULT_VARIABLE _hulk_diligent_patch_status)
        if(NOT _hulk_diligent_patch_status EQUAL 0)
            message(FATAL_ERROR "Pinned independent Diligent Vulkan preparation failed")
        endif()
        hulk_prepare_diligent_clangcl_release_flags()
        add_subdirectory("${_hulk_diligent_source}"
            "${CMAKE_BINARY_DIR}/diligent-core" EXCLUDE_FROM_ALL)
        hulk_configure_diligent_cpu_isa()
        target_compile_definitions(incredible_hulk PRIVATE HULK_EOR_ONLY=1)
        # In the direct XEX build, eor_win32_startup.cpp is owned by the
        # C++23 hulk_xex_eor_bridge library. Compiling it here as well creates
        # duplicate external definitions in the final executable.
        if(NOT HULK_XEX_DIRECT_BRIDGE_OWNS_EOR_SOURCES)
            target_sources(incredible_hulk PRIVATE src/eor_win32_startup.cpp)
        endif()
        message(STATUS "Hulk Windows: independent EoR Vulkan; compatibility renderer not linked")
    else()
        add_subdirectory("${HULK_NATIVE_X_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/hulk_native_x_renderer")
        target_sources(incredible_hulk PRIVATE dev/legacy_native_x/native_x_hulk_profile.cpp dev/legacy_native_x/native_x_renderer_hulk.cpp)
    endif()
    if(HULK_XEX_DIRECT_BRIDGE_OWNS_EOR_SOURCES)
        # These four bridge translation units are already compiled exactly
        # once by the C++23 hulk_xex_eor_bridge static library. Only the
        # generated PPC hook table remains an executable-owned source.
        target_sources(incredible_hulk PRIVATE "${_hulk_hooks}")
    else()
        target_sources(incredible_hulk PRIVATE src/eor_xdk_hook_bridge.cpp
            src/eor_xdk_guest_memory.cpp
            src/eor_xdk_fmod_bridge.cpp
            src/eor_xex_host_bridge.cpp
            "${_hulk_hooks}")
    endif()
    if(HULK_NATIVE_GPU_HOOK_PROBE)
        target_sources(incredible_hulk PRIVATE dev/diagnostics/native_gpu_hook_probe.cpp)
        target_compile_definitions(incredible_hulk PRIVATE HULK_NATIVE_GPU_HOOK_PROBE=1)
    endif()
    # Native EoR GPU sources are compiled outside the ReXGlue executable
    # target. Keep only the current host-output adapter on the game side.
    if(WIN32)
        hulk_add_eor_vulkan_host_target()
        if(HULK_EOR_ONLY)
            target_compile_definitions(hulk_eor_win32_vulkan_host PRIVATE HULK_DILIGENT_PRESENT_RESULT=1)
        endif()
    endif()
    hulk_add_eor_native_gpu_target()
    if(WIN32 AND HULK_EOR_ONLY)
        # Optional cloud QA, never part of the default build or game ZIP.
        # It links the same direct-ARC native renderer as the game.
        add_executable(hulk_cloud_vulkan_probe EXCLUDE_FROM_ALL ../ci/hulk_cloud_vulkan_probe.cpp)
        target_link_libraries(hulk_cloud_vulkan_probe PRIVATE hulk_eor_native_gpu user32)
        target_compile_definitions(hulk_cloud_vulkan_probe PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        # Cloud-only fixture uses the exact same linked production renderer.
        add_executable(hulk_cloud_vulkan_pixel_test EXCLUDE_FROM_ALL tests/eor_vulkan_original_ui_test.cpp)
        if(NOT TARGET hulk_original_archive_compat)
            message(FATAL_ERROR "Original EoR Vulkan pixel test requires the original IND/ARC source adapter.")
        endif()
        target_link_libraries(hulk_cloud_vulkan_pixel_test PRIVATE hulk_eor_native_gpu hulk_original_archive_compat volk::volk Vulkan::Headers)
        target_compile_definitions(hulk_cloud_vulkan_pixel_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        hulk_enable_native_host_exceptions(hulk_cloud_vulkan_pixel_test)
    endif()
    if(NOT WIN32)
        # Legacy non-Windows compatibility output only. Production Windows
        # uses the independent Vulkan transfer in hulk_eor_win32_vulkan_host.
        target_sources(incredible_hulk PRIVATE src/eor_diligent_host_output.cpp)
    endif()
    target_link_libraries(incredible_hulk PRIVATE hulk_eor_native_gpu
        Diligent-GraphicsEngineVkInterface Diligent-Common volk::volk Vulkan::Headers)
    target_include_directories(incredible_hulk PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/dev/diagnostics")
    if(NOT HULK_EOR_ONLY)
        target_link_libraries(incredible_hulk PRIVATE native_x_renderer::native_x_renderer)
        target_include_directories(incredible_hulk PRIVATE "${HULK_NATIVE_X_SOURCE_DIR}/src")
        native_x_renderer_copy_runtime(incredible_hulk)
    endif()
    target_compile_definitions(incredible_hulk PRIVATE HULK_NATIVE_X_LINKED=1)

    if(WIN32 AND NOT HULK_EOR_ONLY)
        # rc.exe searches its current work directory and /I paths; a relative
        # RCDATA path in src/incredible_hulk.rc fails from Ninja build dirs.
        # Generate a separate Windows resource with a deterministic absolute
        # forward-slash filename. No extra INI is shipped beside the EXE.
        file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/dev/legacy_native_x/hulk_native_x_profile.ini" _hulk_profile_asset)
        set(_hulk_profile_resource "${CMAKE_CURRENT_BINARY_DIR}/hulk_native_profile.rc")
        file(WRITE "${_hulk_profile_resource}" "3001 RCDATA \"${_hulk_profile_asset}\"\n")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/dev/legacy_native_x/hulk_native_x_profile.ini")
        set_source_files_properties("${_hulk_profile_resource}" PROPERTIES
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/dev/legacy_native_x/hulk_native_x_profile.ini")
        target_sources(incredible_hulk PRIVATE "${_hulk_profile_resource}")
    endif()
endif()

# PM4 address evidence only; this never redirects drawing. opt-in developer tool.
option(HULK_XDK_PM4_PROBE "Log limited hits at candidate XDK PM4 builders" OFF)
if(HULK_XDK_PM4_PROBE)
    target_sources(incredible_hulk PRIVATE dev/diagnostics/xdk_pm4_probe.cpp)
endif()

# Read-only diagnostics: Xbox controller pollers identified in the supplied recomp EXE.
# These probes ONLY log and call through. They do not provide direct mouse/camera input.
option(HULK_GAME_INPUT_PROBE "Trace controller polling callsites (developer only)" OFF)
if(HULK_GAME_INPUT_PROBE)
    target_sources(incredible_hulk PRIVATE dev/diagnostics/game_input_probe.cpp)
endif()

# Record the exact checked-out revision in the executable itself. A stale
# file copied over a new ZIP cannot masquerade as a newly compiled build.
execute_process(COMMAND git rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE _hulk_revision_result
    OUTPUT_VARIABLE _hulk_source_revision
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
string(LENGTH "${_hulk_source_revision}" _hulk_revision_length)
if(NOT _hulk_revision_result EQUAL 0 OR NOT _hulk_revision_length EQUAL 40 OR
   NOT _hulk_source_revision MATCHES "^[0-9a-f]+$")
    set(_hulk_source_revision "unknown")
endif()
# Only main.cpp owns the source identity. Applying the changing SHA to
# every game source invalidated otherwise identical objects every commit.
set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    HULK_SOURCE_REVISION="${_hulk_source_revision}")
string(REPLACE "." "," HULK_VERSION_COMMAS "${HULK_VERSION}")
target_compile_definitions(incredible_hulk PRIVATE
    HULK_VERSION="${HULK_VERSION}" HULK_VERSION_COMMAS=${HULK_VERSION_COMMAS},0
    # Developer aids (HULK_DEV_PAD, HULK_DUMP_IMAGE) only outside release builds.
    $<$<NOT:$<CONFIG:Release>>:HULK_DEV_TOOLS>)

# A link map of every build, kept with each release (release-maps/<version>) to read crash addresses later.
if(WIN32)
    target_link_options(incredible_hulk PRIVATE "LINKER:/MAP:${CMAKE_CURRENT_BINARY_DIR}/incredible_hulk.map")
endif()
