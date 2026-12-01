# Collect engine sources into APORIA_SOURCES.
#
# Sources are globbed per module; CONFIGURE_DEPENDS re-runs CMake when files are
# added or removed. Each module only pulls its own directories, so the
# APORIA_ENABLE_* options still decide what is compiled.
#
# When source patches are active, APORIA_SRC_DIR points to a staged copy of
# src/ (with patches already applied) and the glob picks up the new files.

file(GLOB APORIA_SOURCES CONFIGURE_DEPENDS "${APORIA_SRC_DIR}/*.cpp")

# Core (Game/Scene) moved into src/Core during the 1.0.0 layout pass; it is
# always part of the library, whatever optional modules are on. Recursive so
# relocated modules (e.g. src/Core/Support) keep being compiled.
file(GLOB_RECURSE APORIA_CORE_SOURCES CONFIGURE_DEPENDS
    "${APORIA_SRC_DIR}/Core/*.cpp")
list(APPEND APORIA_SOURCES ${APORIA_CORE_SOURCES})

if(APORIA_ENABLE_INPUT)
    # Win32 input source is always compiled.
    file(GLOB APORIA_INPUT_SOURCES CONFIGURE_DEPENDS
        "${APORIA_SRC_DIR}/Input/Platform/Win32/Input/*.cpp")
    list(APPEND APORIA_SOURCES ${APORIA_INPUT_SOURCES})

    # SDL3 / GLFW input sources are NOT compiled in the main build — they
    # require SDL3/GLFW headers which are only fetched in the render-test
    # CMakeLists.txt files.  If you need SDL3/GLFW in the main build, add
    # FetchContent (or use a system installation) and re-enable the GLOB below.

    # if(APORIA_INPUT_SDL3)
    #     file(GLOB APORIA_INPUT_SDL3_SOURCES CONFIGURE_DEPENDS
    #         "${APORIA_SRC_DIR}/Input/Platform/SDL3/Input/*.cpp")
    #     list(APPEND APORIA_SOURCES ${APORIA_INPUT_SDL3_SOURCES})
    # endif()

    # if(APORIA_INPUT_GLFW)
    #     file(GLOB APORIA_INPUT_GLFW_SOURCES CONFIGURE_DEPENDS
    #         "${APORIA_SRC_DIR}/Input/Platform/Glfw/Input/*.cpp")
    #     list(APPEND APORIA_SOURCES ${APORIA_INPUT_GLFW_SOURCES})
    # endif()
endif()

if(APORIA_ENABLE_PHYSICS)
    file(GLOB_RECURSE APORIA_PHYSICS_SOURCES CONFIGURE_DEPENDS
        "${APORIA_SRC_DIR}/Physics/*.cpp"
        "${APORIA_SRC_DIR}/Terrain/*.cpp")
    list(APPEND APORIA_SOURCES ${APORIA_PHYSICS_SOURCES})
endif()

if(APORIA_ENABLE_GRAPHICS)
    # Recursively collect Device/ files, but EXCLUDE Platform/ (input backends
    # are only compiled when SDL3/GLFW headers are available — see top of file).
    file(GLOB_RECURSE APORIA_DEVICE_SUB CONFIGURE_DEPENDS
        "${APORIA_SRC_DIR}/Device/*.cpp")
    # Input backends live under src/Input/Platform, not Device/; they are
    # collected by the input block above, so nothing to strip here.

    # Remove duplicate Device.cpp (already in APORIA_DEVICE_SUB, keep once).
    file(GLOB APORIA_DEVICE_ROOT CONFIGURE_DEPENDS
        "${APORIA_SRC_DIR}/Device/*.cpp")
    list(REMOVE_ITEM APORIA_DEVICE_SUB ${APORIA_DEVICE_ROOT})
    list(APPEND APORIA_DEVICE_SUB ${APORIA_DEVICE_ROOT})

    file(GLOB_RECURSE APORIA_GRAPHICS_SUB CONFIGURE_DEPENDS
        "${APORIA_SRC_DIR}/Graphics/*.cpp")
    list(APPEND APORIA_SOURCES ${APORIA_DEVICE_SUB} ${APORIA_GRAPHICS_SUB})
endif()
