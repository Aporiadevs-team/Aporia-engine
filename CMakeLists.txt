cmake_minimum_required(VERSION 3.25)
project(AporiaEngine VERSION 0.1.0 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Options)   # build options + language settings
include(Patches)   # source-patch overlay; may redirect APORIA_*_DIR to a stage
include(Sources)   # APORIA_SOURCES (globbed per module)
include(Runtime)   # aporia_stage_engine_runtime() + host executable helper

# ---------------------------------------------------------------------------
# AporiaEngine shared library
# ---------------------------------------------------------------------------
add_library(AporiaEngine SHARED ${APORIA_SOURCES})
add_library(Aporia::Engine ALIAS AporiaEngine)

# Optional per-project build-time overrides (e.g. target_link_libraries for
# libraries pulled in by source patches).  Only populated when patches are on.
if(APORIA_PATCH_LINK_SCRIPT)
    include("${APORIA_PATCH_LINK_SCRIPT}")
endif()

target_compile_features(AporiaEngine PUBLIC cxx_std_20)
target_include_directories(AporiaEngine
    PUBLIC
        # Public API headers live in the api branch and are mirrored here by
        # sync-api.bat. The local include/ stays as a fallback for checkouts
        # that do not have extern/Aporia-API populated yet.
        $<BUILD_INTERFACE:${APORIA_API_INCLUDE_DIR}>
        $<BUILD_INTERFACE:${APORIA_INCLUDE_DIR}>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        "${APORIA_SRC_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/extern/stb")
target_compile_definitions(AporiaEngine PRIVATE APORIA_BUILDING_LIBRARY)
target_compile_definitions(AporiaEngine INTERFACE APORIA_USING_LIBRARY)

# stb_truetype emits a wall of warnings; silence it for that single file.
set_source_files_properties(${APORIA_SRC_DIR}/Graphics/Text/FontAtlasBuilder.cpp
    PROPERTIES COMPILE_OPTIONS "/w")

if(MSVC)
    target_compile_options(AporiaEngine PRIVATE /W4 /permissive-)
else()
    target_compile_options(AporiaEngine PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(AporiaEngine PROPERTIES
    OUTPUT_NAME "AporiaEngine"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
if(WIN32)
    set_target_properties(AporiaEngine PROPERTIES PREFIX "")
endif()

# ---------------------------------------------------------------------------
# Optional modules
# ---------------------------------------------------------------------------
if(APORIA_ENABLE_PHYSICS)
    target_compile_definitions(AporiaEngine PUBLIC APORIA_ENGINE_HAS_PHYSICS)
endif()

if(APORIA_ENABLE_INPUT)
    target_compile_definitions(AporiaEngine PUBLIC APORIA_ENGINE_HAS_INPUT)
    if(APORIA_INPUT_SDL3 AND TARGET SDL3::SDL3)
        target_link_libraries(AporiaEngine PRIVATE SDL3::SDL3)
    endif()
    if(APORIA_INPUT_GLFW AND TARGET glfw)
        target_link_libraries(AporiaEngine PRIVATE glfw)
    endif()
endif()

if(APORIA_ENABLE_GRAPHICS)
    include(Shaders)  # Vulkan + SPIR-V compile, AporiaVulkanShaders target
    # Vulkan include dirs come automatically via Vulkan::Vulkan target link
    # (see line 76 below). Do NOT add a separate target_include_directories
    # for ${Vulkan_INCLUDE_DIRS} — it is undefined and causes build failures.
    target_compile_definitions(AporiaEngine PUBLIC APORIA_ENGINE_HAS_GRAPHICS)
    target_compile_definitions(AporiaEngine PRIVATE
        "APORIA_VULKAN_SHADER_DIR=\"${APORIA_VULKAN_SHADER_DIR}\"")
    if(APORIA_EXPERIMENTAL)
        target_compile_definitions(AporiaEngine PUBLIC APORIA_EXPERIMENTAL=1)
    endif()
    if(APORIA_SEASONS)
        target_compile_definitions(AporiaEngine PUBLIC APORIA_SEASONS=1)
    endif()
    target_link_libraries(AporiaEngine PRIVATE Vulkan::Vulkan)
    if(WIN32)
        target_link_libraries(AporiaEngine PRIVATE user32)
    endif()
    add_dependencies(AporiaEngine AporiaVulkanShaders)
endif()

# ---------------------------------------------------------------------------
# Install rules for downstream projects (find_package(AporiaEngine))
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS AporiaEngine
    EXPORT AporiaEngineTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

install(DIRECTORY ${APORIA_INCLUDE_DIR}/Aporia
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.hpp")

install(EXPORT AporiaEngineTargets
    NAMESPACE Aporia::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AporiaEngine)

# ---------------------------------------------------------------------------
# Tests, render tests and host samples
# ---------------------------------------------------------------------------
include(Tests)
