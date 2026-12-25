# ============================================================================
# Basicengine - root CMake configuration
# ----------------------------------------------------------------------------
# Requirements:
#   * CMake 3.20+, C++17, position-independent code
#   * BE_BUILD_SHARED controls .so/.dll/.dylib vs .a/.lib
#   * Core modules (Rule 3): math_core, rendering_engine, physics_library,
#     audio_engine, gui_engine, input_library, networking_library,
#     animation_engine
#   * Platform backends selected by OS (Rule 1: no OS/JNI/ObjC headers in core/)
#   * BE_API export macro lives in platform/export.h (Rule 2)
#
# Example invocations
# -------------------
# Desktop (GitHub Actions, Linux/macOS/Windows):
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBE_BUILD_SHARED=ON
#   cmake --build build --config Release
#   cmake --install build --prefix /tmp/be-install
#
# Android NDK:
#   cmake -S . -B build-android \
#         -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
#         -DANDROID_ABI=arm64-v8a \
#         -DANDROID_PLATFORM=android-21 \
#         -DCMAKE_BUILD_TYPE=Release \
#         -DBE_BUILD_SHARED=ON
#   cmake --build build-android -j
#
# iOS / macOS (Xcode generator):
#   cmake -S . -B build-ios -G Xcode \
#         -DCMAKE_SYSTEM_NAME=iOS \
#         -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
#         -DBE_BUILD_SHARED=ON
#   cmake --build build-ios --config Release
# ============================================================================

cmake_minimum_required(VERSION 3.20)

project(Basicengine
  VERSION 0.1.0
  DESCRIPTION "Basicengine - cross-platform C++17 game engine"
  LANGUAGES CXX
)

# ---------------------------------------------------------------------------
# Global language / build settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Build options
# ---------------------------------------------------------------------------
option(BE_BUILD_SHARED      "Build Basicengine as a shared library (.so/.dll/.dylib)" ON)
option(BE_ENABLE_GLES       "Link Android GLESv3 when available"   ON)
option(BE_ENABLE_OPENSLES   "Link Android OpenSL ES when available" ON)
option(BE_ENABLE_AAUDIO     "Link Android AAudio when available"   ON)

# ---------------------------------------------------------------------------
# Core modules (Rule 3: public headers under core/<module>/include/,
#               implementations under core/<module>/src/)
# ---------------------------------------------------------------------------
set(BE_CORE_MODULES
  math_core
  rendering_engine
  physics_library
  audio_engine
  gui_engine
  input_library
  networking_library
  animation_engine
)

set(BE_CORE_SOURCES)
set(BE_CORE_HEADERS)
set(BE_CORE_INCLUDE_DIRS)

foreach(mod IN LISTS BE_CORE_MODULES)
  set(_mod_dir "${CMAKE_CURRENT_SOURCE_DIR}/core/${mod}")
  if(EXISTS "${_mod_dir}/src")
    file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${_mod_dir}/src/*.cpp")
    list(APPEND BE_CORE_SOURCES ${_srcs})
  endif()
  if(EXISTS "${_mod_dir}/include")
    file(GLOB_RECURSE _hdrs CONFIGURE_DEPENDS
      "${_mod_dir}/include/*.h"
      "${_mod_dir}/include/*.hpp")
    list(APPEND BE_CORE_HEADERS ${_hdrs})
    list(APPEND BE_CORE_INCLUDE_DIRS "${_mod_dir}/include")
  endif()
endforeach()

# ---------------------------------------------------------------------------
# Platform sources (Rule 1: strictly one backend per OS)
# ---------------------------------------------------------------------------
set(BE_PLATFORM_SOURCES)
set(BE_PLATFORM_LIBS)

if(ANDROID)
  # Android: JNI bridge, log + android + optional GLES/OpenSL ES/AAudio
  list(APPEND BE_PLATFORM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/platform/jni_bridge.cpp")
  list(APPEND BE_PLATFORM_LIBS log android)

  if(BE_ENABLE_GLES)
    find_library(BE_LIB_GLES GLESv3)
    if(BE_LIB_GLES)
      list(APPEND BE_PLATFORM_LIBS ${BE_LIB_GLES})
    endif()
  endif()
  if(BE_ENABLE_OPENSLES)
    find_library(BE_LIB_OPENSLES OpenSLES)
    if(BE_LIB_OPENSLES)
      list(APPEND BE_PLATFORM_LIBS ${BE_LIB_OPENSLES})
    endif()
  endif()
  if(BE_ENABLE_AAUDIO)
    find_library(BE_LIB_AAUDIO aaudio)
    if(BE_LIB_AAUDIO)
      list(APPEND BE_PLATFORM_LIBS ${BE_LIB_AAUDIO})
    endif()
  endif()

elseif(APPLE)
  # Apple (iOS/tvOS/watchOS/macOS): Objective-C++ main
  enable_language(OBJCXX)
  list(APPEND BE_PLATFORM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/platform/main_apple.mm")

  # Determine which Apple platform we are building for.
  #   iOS / tvOS       -> UIKit (UIView, CGRect, CADisplayLink)
  #   macOS (Darwin)   -> Cocoa / AppKit
  #   watchOS          -> WatchKit (not supported by main_apple.mm today; we
  #                       include it in the UIKit branch to keep the check
  #                       explicit and avoid silently linking nothing)
  set(BE_APPLE_USE_UIKIT OFF)
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR
     CMAKE_SYSTEM_NAME STREQUAL "tvOS" OR
     CMAKE_SYSTEM_NAME STREQUAL "watchOS")
    set(BE_APPLE_USE_UIKIT ON)
  endif()

  find_library(BE_LIB_FOUNDATION Foundation)
  find_library(BE_LIB_METAL      Metal)
  find_library(BE_LIB_QUARTZCORE QuartzCore)
  if(BE_LIB_FOUNDATION) list(APPEND BE_PLATFORM_LIBS ${BE_LIB_FOUNDATION}) endif()
  if(BE_LIB_METAL)      list(APPEND BE_PLATFORM_LIBS ${BE_LIB_METAL})      endif()
  if(BE_LIB_QUARTZCORE) list(APPEND BE_PLATFORM_LIBS ${BE_LIB_QUARTZCORE}) endif()

  if(BE_APPLE_USE_UIKIT)
    # iOS/tvOS (and watchOS-by-convention): UIKit provides UIView/CGRect
    # and CADisplayLink is in QuartzCore (already linked above).
    find_library(BE_LIB_UIKIT UIKit)
    if(BE_LIB_UIKIT) list(APPEND BE_PLATFORM_LIBS ${BE_LIB_UIKIT}) endif()
  else()
    # macOS: Cocoa (AppKit + Foundation umbrella) for NSWindow/NSView.
    find_library(BE_LIB_COCOA Cocoa)
    if(BE_LIB_COCOA) list(APPEND BE_PLATFORM_LIBS ${BE_LIB_COCOA}) endif()
  endif()

elseif(WIN32 OR UNIX)
  # Windows / Linux / other non-Android, non-Apple UNIX
  list(APPEND BE_PLATFORM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/platform/main_desktop.cpp")

  if(WIN32)
    list(APPEND BE_PLATFORM_LIBS ws2_32)
  elseif(UNIX)
    find_package(Threads REQUIRED)
    list(APPEND BE_PLATFORM_LIBS Threads::Threads ${CMAKE_DL_LIBS})
  endif()

else()
  message(FATAL_ERROR "Basicengine: unsupported target platform")
endif()

# ---------------------------------------------------------------------------
# Library target
# ---------------------------------------------------------------------------
if(BE_BUILD_SHARED)
  set(_be_lib_type SHARED)
else()
  set(_be_lib_type STATIC)
endif()

add_library(basicengine ${_be_lib_type}
  ${BE_CORE_SOURCES}
  ${BE_CORE_HEADERS}
  ${BE_PLATFORM_SOURCES}
)

set_target_properties(basicengine PROPERTIES
  OUTPUT_NAME                "Basicengine"
  CXX_STANDARD               17
  CXX_STANDARD_REQUIRED      ON
  CXX_EXTENSIONS             OFF
  POSITION_INDEPENDENT_CODE  ON
  # Rule 2 + shared build: define BE_BUILDING_DLL only while compiling the
  # shared object itself (private), so export.h knows to use dllexport.
  DEFINE_SYMBOL              "BE_BUILDING_DLL"
)

if(BE_BUILD_SHARED)
  # Hidden visibility is required so BE_API's visibility("default") is
  # meaningful on GCC/Clang (Linux/macOS/Android NDK). MSVC ignores it.
  set_target_properties(basicengine PROPERTIES
    CXX_VISIBILITY_PRESET    hidden
    VISIBILITY_INLINES_HIDDEN ON
  )
  # Consumers of the shared library need to know it's shared so export.h
  # selects dllimport on Windows.
  target_compile_definitions(basicengine PUBLIC BE_BUILD_SHARED)
endif()

# Public include roots:
#   * `${CMAKE_CURRENT_SOURCE_DIR}`        -> `#include "platform/export.h"`
#   * `${CMAKE_CURRENT_SOURCE_DIR}/core`   -> `#include "math_core/vec3.h"`
#   * each `<module>/include`              -> `#include "vec3.h"`
target_include_directories(basicengine
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core>
    $<INSTALL_INTERFACE:include>
)

foreach(dir IN LISTS BE_CORE_INCLUDE_DIRS)
  target_include_directories(basicengine PUBLIC
    $<BUILD_INTERFACE:${dir}>
    $<INSTALL_INTERFACE:include>
  )
endforeach()

# Propagate engine version to public headers (e.g. BE_VERSION_STRING).
target_compile_definitions(basicengine PUBLIC
  BE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  BE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  BE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
  BE_VERSION_STRING="${PROJECT_VERSION}"
)

# Platform-specific link dependencies (private - they are implementation details)
if(BE_PLATFORM_LIBS)
  target_link_libraries(basicengine PRIVATE ${BE_PLATFORM_LIBS})
endif()

# ---------------------------------------------------------------------------
# Install rules
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

install(TARGETS basicengine
  EXPORT  BasicengineTargets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# Public export header (Rule 2)
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/platform/export.h"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/platform"
)

# Public module headers (Rule 3)
foreach(mod IN LISTS BE_CORE_MODULES)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/core/${mod}/include")
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/core/${mod}/include/"
      DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${mod}"
    )
  endif()
endforeach()

install(EXPORT BasicengineTargets
  FILE      BasicengineTargets.cmake
  NAMESPACE Basicengine::
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Basicengine"
)

# ---------------------------------------------------------------------------
# Optional: package config so consumers can use
#   find_package(Basicengine CONFIG REQUIRED)
#   target_link_libraries(app PRIVATE Basicengine::basicengine)
# ---------------------------------------------------------------------------
include(CMakePackageConfigHelpers)

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/BasicengineConfigVersion.cmake"
  VERSION       ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/BasicengineConfig.cmake"
"# Basicengine package configuration\n"
"include(CMakeFindDependencyMacro)\n"
"if(NOT TARGET Basicengine::basicengine)\n"
"  include(\"\${CMAKE_CURRENT_LIST_DIR}/BasicengineTargets.cmake\")\n"
"endif()\n"
)

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/BasicengineConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/BasicengineConfigVersion.cmake"
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Basicengine"
)
