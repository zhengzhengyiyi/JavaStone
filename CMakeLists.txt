cmake_minimum_required(VERSION 3.15)
project(JavaStone VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Ensure consistent output folders on both single-config (Make/Ninja)
# and multi-config generators (Visual Studio / Xcode)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
foreach(OUTPUTCONFIG IN ITEMS Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG_UPPER)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG_UPPER} ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG_UPPER} ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${OUTPUTCONFIG_UPPER} ${CMAKE_BINARY_DIR}/lib)
endforeach()

find_package(OpenGL REQUIRED)
find_package(glfw3 CONFIG QUIET)
if(NOT glfw3_FOUND)
    find_package(glfw3 REQUIRED)
endif()
find_package(PNG REQUIRED)
find_package(ZLIB REQUIRED)
# vcpkg's static zlib config exports ZLIB::ZLIBSTATIC only; PNG's interface
# and our link line expect ZLIB::ZLIB. Alias it when the shared name is absent.
if(NOT TARGET ZLIB::ZLIB AND TARGET ZLIB::ZLIBSTATIC)
    add_library(ZLIB::ZLIB ALIAS ZLIB::ZLIBSTATIC)
endif()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
# Render sources include <GL/glew.h> on every non-Apple platform (Windows,
# Linux) — opengl32 only exports GL 1.1 there, so the loader lib is required.
if(NOT APPLE)
    find_package(GLEW REQUIRED)
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS "include/*.h")

# src/util/math/Vec3i.cpp defines a second Math::Vec3i that conflicts with
# the one in BlockPos.h/BlockPos.cpp (ODR violation; clang's linker merges
# it silently, GNU ld errors). Nothing references it — exclude it.
list(REMOVE_ITEM SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/util/math/Vec3i.cpp")

add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/include)

# Support both vcpkg/upstream (glfw) and Homebrew/older Findglfw3 targets
if(TARGET glfw)
    set(GLFW_TARGET glfw)
elseif(TARGET glfw3::glfw)
    set(GLFW_TARGET glfw3::glfw)
else()
    set(GLFW_TARGET ${GLFW3_LIBRARIES})
endif()

set(EXTRA_LIBS)
if(NOT APPLE)
    list(APPEND EXTRA_LIBS GLEW::GLEW)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE OpenGL::GL ${GLFW_TARGET} PNG::PNG ZLIB::ZLIB ${EXTRA_LIBS})

# Export all symbols so the SIGSEGV handler's backtrace_symbols_fd can
# resolve function names in crash reports (needs no -g, just symtab).
if(APPLE)
    target_link_options(${PROJECT_NAME} PRIVATE LINKER:-export_dynamic)
    # Optional: build a double-clickable JavaStone.app on macOS
    # set_target_properties(${PROJECT_NAME} PROPERTIES MACOSX_BUNDLE ON)
elseif(UNIX)
    target_link_options(${PROJECT_NAME} PRIVATE LINKER:-export-dynamic)
endif()

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE gdi32 psapi ws2_32)
    # Optional: hide the console window on Windows Release builds (requires WinMain or entry point)
    # set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
elseif(APPLE)
    find_library(COCOA_LIBRARY Cocoa REQUIRED)
    find_library(IOKIT_LIBRARY IOKit REQUIRED)
    find_library(COREVIDEO_LIBRARY CoreVideo REQUIRED)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${COCOA_LIBRARY} ${IOKIT_LIBRARY} ${COREVIDEO_LIBRARY})
endif()

# mingw's libstdc++ is stricter than clang's libc++ about transitive
# includes — sources rely on headers pulled in indirectly on macOS.
# Force-include the common std headers for Windows builds only; the macOS
# build is completely unaffected.
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_compile_options(${PROJECT_NAME} PRIVATE
        "-include${CMAKE_CURRENT_SOURCE_DIR}/cmake/forced_std_includes.h")
endif()

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/data" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/data" "${CMAKE_BINARY_DIR}/data"
    # Embed assets/ + data/ into the executable as a self-extracting
    # payload (tools/pack_javastone_payload.py appends it with a footer).
    COMMAND ${Python3_EXECUTABLE}
        "${PROJECT_SOURCE_DIR}/tools/pack_javastone_payload.py"
        "$<TARGET_FILE:${PROJECT_NAME}>"
        "${PROJECT_SOURCE_DIR}/assets"
        "${PROJECT_SOURCE_DIR}/data"
    VERBATIM
)
