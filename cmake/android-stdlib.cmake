if(CMAKE_CXX_STDLIB_MODULES_JSON)
    return()
endif()

# NDK r30 ships libc++ module sources on Linux, but no metadata for Android.
set(_ndk_modules "${ANDROID_TOOLCHAIN_ROOT}/share/libc++/v1")
if(NOT EXISTS "${_ndk_modules}/std.cppm")
    message(FATAL_ERROR "Set ANDROID_NDK_HOME to an NDK with libc++ modules (r30 or newer on Linux).")
endif()

# A module cannot export Bionic's static inline C functions. Keep ctype linkage
# consistent for importers, and disable fortify wrappers only in the modules.
add_compile_definitions("$<$<COMPILE_LANGUAGE:CXX>:__BIONIC_CTYPE_INLINE=inline>")
foreach(_module std std.compat)
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/android-stdlib/${_module}.cppm" CONTENT [=[
#undef _FORTIFY_SOURCE
#define __BIONIC_CTYPE_INLINE inline
#include "@_ndk_modules@/@_module@.cppm"
]=] @ONLY)
endforeach()

set(CMAKE_CXX_STDLIB_MODULES_JSON "${CMAKE_BINARY_DIR}/android-stdlib/libc++.modules.json")
file(CONFIGURE OUTPUT "${CMAKE_CXX_STDLIB_MODULES_JSON}" CONTENT [=[
{
    "version": 1,
    "revision": 1,
    "modules": [
        { "logical-name": "std", "source-path": "std.cppm", "is-std-library": true },
        { "logical-name": "std.compat", "source-path": "std.compat.cppm", "is-std-library": true }
    ]
}
]=])
