cmake_minimum_required(VERSION 3.20)
project(PewViewNative LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WIN32_EXECUTABLE OFF)

add_library(PewView.NativeShell SHARED PewView.NativeShell.cpp)
set_target_properties(PewView.NativeShell PROPERTIES PREFIX "")
target_compile_definitions(PewView.NativeShell PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.NativeShell PRIVATE shlwapi gdiplus ole32 oleaut32 advapi32 gdi32 user32 shell32)
target_link_options(PewView.NativeShell PRIVATE -static -static-libgcc -static-libstdc++)

add_executable(PewView.NativeSetup PewView.NativeSetup.cpp)
set_property(TARGET PewView.NativeSetup PROPERTY LINK_FLAGS "-Wl,--subsystem,windows")
target_sources(PewView.NativeSetup PRIVATE PewView.NativeSetup.rc)
target_compile_definitions(PewView.NativeSetup PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.NativeSetup PRIVATE advapi32 shell32 shlwapi)
target_link_options(PewView.NativeSetup PRIVATE -static -static-libgcc -static-libstdc++)

add_executable(PewView.NativeProbe PewView.NativeProbe.cpp)
target_compile_definitions(PewView.NativeProbe PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.NativeProbe PRIVATE ole32 gdi32 shell32)
target_link_options(PewView.NativeProbe PRIVATE -static -static-libgcc -static-libstdc++)
