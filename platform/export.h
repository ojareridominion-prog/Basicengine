#ifndef BE_PLATFORM_EXPORT_H
#define BE_PLATFORM_EXPORT_H

/* ==========================================================================
 * Basicengine public export macro
 * --------------------------------------------------------------------------
 * Rule 2: every public C/C++ entry point MUST be declared with BE_API:
 *
 *     #include "platform/export.h"
 *
 *     BE_API const char* be_version_string(void);
 *     BE_API int         be_engine_init(int argc, char** argv);
 *
 * Expansion
 * ---------
 *   Shared build (BE_BUILD_SHARED defined by the consumer / target):
 *     Windows (MSVC / clang-cl / MinGW):
 *         - while building the DLL (BE_BUILDING_DLL): __declspec(dllexport)
 *         - consumers:                                __declspec(dllimport)
 *     GCC / Clang (Android NDK, Linux, macOS):
 *         - __attribute__((visibility("default")))
 *     Other toolchains:
 *         - empty
 *   Static build (BE_BUILD_SHARED not defined, e.g. .a/.lib):
 *         - empty
 *
 * Wiring (see root CMakeLists.txt):
 *   - BE_BUILD_SHARED  is defined PUBLIC  on the target when it is shared.
 *   - BE_BUILDING_DLL  is defined PRIVATE on the target when it is shared
 *                      (via CMake's DEFINE_SYMBOL property).
 *
 * Rule 1 compliance: this header intentionally includes no OS, JNI, Win32,
 * Cocoa, Metal, or Objective-C headers. It is safe to include from `core/`.
 * ========================================================================== */

#if defined(BE_BUILD_SHARED)

  /* ---------- Windows ---------- */
#  if defined(_WIN32) || defined(_WIN64)

#    if defined(_MSC_VER)
       /* MSVC and clang-cl. */
#      if defined(BE_BUILDING_DLL)
#        define BE_API __declspec(dllexport)
#      else
#        define BE_API __declspec(dllimport)
#      endif

#    elif defined(__GNUC__) || defined(__clang__)
       /* MinGW-w64 (GCC) on Windows. */
#      if defined(BE_BUILDING_DLL)
#        define BE_API __attribute__((dllexport))
#      else
#        define BE_API __attribute__((dllimport))
#      endif

#    else
#      define BE_API
#    endif

  /* ---------- GCC / Clang on ELF & Mach-O ---------- */
  /* Android NDK, Linux, macOS (i386 / x86_64 / arm / arm64). */
#  elif defined(__GNUC__) || defined(__clang__)
#    define BE_API __attribute__((visibility("default")))

#  else
#    define BE_API
#  endif

#else
  /* Static library (.a / .lib): nothing to export. */
#  define BE_API
#endif

/* --------------------------------------------------------------------------
 * Version macros - populated from CMakeLists.txt via target_compile_definitions.
 * Fallback values keep this header self-contained for external consumers that
 * only pull in the header (e.g. ABI shims).
 * -------------------------------------------------------------------------- */
#ifndef BE_VERSION_MAJOR
#define BE_VERSION_MAJOR 0
#endif
#ifndef BE_VERSION_MINOR
#define BE_VERSION_MINOR 1
#endif
#ifndef BE_VERSION_PATCH
#define BE_VERSION_PATCH 0
#endif
#ifndef BE_VERSION_STRING
#define BE_VERSION_STRING "0.1.0"
#endif

/* --------------------------------------------------------------------------
 * Example public C entry point. Implementing translation units must provide
 * a definition (typically platform/main_desktop.cpp, platform/main_apple.mm,
 * or platform/jni_bridge.cpp).
 * -------------------------------------------------------------------------- */
#ifdef __cplusplus
extern "C" {
#endif

BE_API const char* be_version_string(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* BE_PLATFORM_EXPORT_H */
