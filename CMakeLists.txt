cmake_minimum_required(VERSION 3.15)
project(JavaStone VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

include_directories(${PROJECT_SOURCE_DIR}/include)

find_package(OpenGL REQUIRED)
find_package(glfw3 REQUIRED)
find_package(PNG REQUIRED)
find_package(ZLIB REQUIRED)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS "include/*.h")

add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

target_link_libraries(${PROJECT_NAME} PRIVATE OpenGL::GL glfw PNG::PNG ZLIB::ZLIB)

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/data" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/data" "${CMAKE_BINARY_DIR}/data"
)

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE gdi32 psapi)
elseif(APPLE)
    find_library(COCOA_LIBRARY Cocoa)
    find_library(IOKIT_LIBRARY IOKit)
    find_library(COREVIDEO_LIBRARY CoreVideo)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${COCOA_LIBRARY} ${IOKIT_LIBRARY} ${COREVIDEO_LIBRARY})
endif()

# Headless ghost-chunk regression test: boots a real IntegratedServer +
# InMemoryNetworkBridge with a fake client — no window, GL context or human
# input required. Same sources as the game minus src/main.cpp.
set(GHOST_TEST_SOURCES ${SOURCES})
list(REMOVE_ITEM GHOST_TEST_SOURCES "${PROJECT_SOURCE_DIR}/src/main.cpp")
add_executable(GhostChunkTest tmp/test_ghost_chunks.cpp ${GHOST_TEST_SOURCES} ${HEADERS})
target_link_libraries(GhostChunkTest PRIVATE OpenGL::GL glfw PNG::PNG ZLIB::ZLIB)
if(WIN32)
    target_link_libraries(GhostChunkTest PRIVATE gdi32 psapi)
elseif(APPLE)
    target_link_libraries(GhostChunkTest PRIVATE ${COCOA_LIBRARY} ${IOKIT_LIBRARY} ${COREVIDEO_LIBRARY})
endif()
