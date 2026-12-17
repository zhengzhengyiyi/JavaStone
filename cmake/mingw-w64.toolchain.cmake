# CMake toolchain file for cross-compiling JavaStone to Windows (x86_64)
# from macOS/Linux using mingw-w64. Dependencies come from a vcpkg
# x64-mingw-static installation; point VCPKG_ROOT at it (or pass
# -DVCPKG_ROOT=... / -DCMAKE_PREFIX_PATH=... on the command line).
#
# Usage:
#   tools/build_windows.sh
# or manually:
#   cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.toolchain.cmake \
#         -DVCPKG_ROOT=/path/to/vcpkg

if(NOT DEFINED ENV{VCPKG_ROOT} AND NOT DEFINED VCPKG_ROOT)
    message(FATAL_ERROR
        "VCPKG_ROOT is not set. Install vcpkg and the x64-mingw-static "
        "triplet packages (glfw3 libpng zlib glew), then re-run "
        "tools/build_windows.sh or pass -DVCPKG_ROOT=/path/to/vcpkg.")
endif()

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
set(CMAKE_AR x86_64-w64-mingw32-ar)
set(CMAKE_RANLIB x86_64-w64-mingw32-ranlib)

# vcpkg's installed tree for the mingw static triplet.
if(DEFINED VCPKG_ROOT)
    set(_vcpkg_root "${VCPKG_ROOT}")
else()
    set(_vcpkg_root "$ENV{VCPKG_ROOT}")
endif()
set(CMAKE_PREFIX_PATH "${_vcpkg_root}/installed/x64-mingw-static")

set(CMAKE_FIND_ROOT_PATH "${_vcpkg_root}/installed/x64-mingw-static")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# vcpkg static ports only ship config packages (share/<port>/) — no Find
# modules can locate libpng16.a/libzs.a, so prefer config mode globally.
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)

# Fully static link: vcpkg static libs + mingw runtime (libgcc, libstdc++,
# winpthread) all inside the exe — only Windows system DLLs remain as
# imports (kernel32, opengl32, ws2_32, ...).
set(CMAKE_EXE_LINKER_FLAGS "-static")
