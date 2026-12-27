cmake_minimum_required(VERSION 3.20)
project(PewViewNative LANGUAGES CXX)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../assets/categories.json" PEW_CATEGORIES_JSON)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/../assets/DefaultCategories.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/DefaultCategories.generated.hpp"
    @ONLY
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WIN32_EXECUTABLE OFF)
include_directories("${CMAKE_CURRENT_BINARY_DIR}")

add_library(PewView.NativeShell SHARED PewView.NativeShell.cpp)
set_target_properties(PewView.NativeShell PROPERTIES PREFIX "")
target_compile_definitions(PewView.NativeShell PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.NativeShell PRIVATE shlwapi ole32 oleaut32 advapi32 gdi32 user32 shell32 gdiplus windowscodecs)
target_link_options(PewView.NativeShell PRIVATE -static -static-libgcc -static-libstdc++)

add_executable(PewView.Launcher PewView.Launcher.cpp)
set_property(TARGET PewView.Launcher PROPERTY LINK_FLAGS "-Wl,--subsystem,windows -municode")
target_sources(PewView.Launcher PRIVATE PewView.Launcher.rc)
target_compile_definitions(PewView.Launcher PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.Launcher PRIVATE shlwapi shell32 user32 advapi32)
target_link_options(PewView.Launcher PRIVATE -static -static-libgcc -static-libstdc++)

add_executable(PewView.NativeSetup PewView.NativeSetup.cpp)
set_property(TARGET PewView.NativeSetup PROPERTY LINK_FLAGS "-Wl,--subsystem,windows")
target_sources(PewView.NativeSetup PRIVATE PewView.NativeSetup.rc)
target_compile_definitions(PewView.NativeSetup PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.NativeSetup PRIVATE advapi32 shell32 shlwapi ole32 uuid gdiplus)
target_link_options(PewView.NativeSetup PRIVATE -static -static-libgcc -static-libstdc++)

add_executable(PewView.NativeProbe PewView.NativeProbe.cpp)
target_compile_definitions(PewView.NativeProbe PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.NativeProbe PRIVATE ole32 gdi32 shell32)
target_link_options(PewView.NativeProbe PRIVATE -static -static-libgcc -static-libstdc++)

set(VIPS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/vips/vips-dev-8.19")
set(WV2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/webview2")
add_executable(PewView.Diagnostics PewView.Diagnostics.cpp)
set_property(TARGET PewView.Diagnostics PROPERTY LINK_FLAGS "-Wl,--subsystem,windows -municode")
target_compile_definitions(PewView.Diagnostics PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_include_directories(PewView.Diagnostics PRIVATE
    "${VIPS_ROOT}/include"
    "${VIPS_ROOT}/include/glib-2.0"
    "${VIPS_ROOT}/lib/glib-2.0/include"
    "${WV2_ROOT}")
target_link_libraries(PewView.Diagnostics PRIVATE
    shlwapi ole32 oleaut32 uuid gdi32 user32 gdiplus windowscodecs shell32
    "${VIPS_ROOT}/bin/libvips-42.dll"
    "${VIPS_ROOT}/bin/libgobject-2.0-0.dll"
    "${VIPS_ROOT}/bin/libglib-2.0-0.dll")
target_link_options(PewView.Diagnostics PRIVATE -static -static-libgcc -static-libstdc++)
