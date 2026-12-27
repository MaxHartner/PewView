cmake_minimum_required(VERSION 3.21)
project(PewViewSettings LANGUAGES CXX)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../assets/categories.json" PEW_CATEGORIES_JSON)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/../assets/DefaultCategories.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/DefaultCategories.generated.hpp"
    @ONLY
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(SLINT_FEATURE_RENDERER_SOFTWARE ON CACHE BOOL "" FORCE)
set(SLINT_FEATURE_RENDERER_FEMTOVG OFF CACHE BOOL "" FORCE)
set(SLINT_FEATURE_RENDERER_SKIA OFF CACHE BOOL "" FORCE)
set(SLINT_FEATURE_BACKEND_WINIT ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    Slint
    GIT_REPOSITORY https://github.com/slint-ui/slint.git
    GIT_TAG v1.19.1
    SOURCE_SUBDIR api/cpp
)
FetchContent_MakeAvailable(Slint)

add_executable(PewView.Settings WIN32 main.cpp settings.rc)
slint_target_sources(PewView.Settings ui/settings.slint)
target_include_directories(PewView.Settings PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../PewView.NativeShell" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(PewView.Settings PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PewView.Settings PRIVATE Slint::Slint shlwapi ole32 oleaut32 uuid advapi32 shell32 comdlg32 gdi32 gdiplus winhttp user32)
target_link_options(PewView.Settings PRIVATE -municode -static-libgcc -static-libstdc++)
