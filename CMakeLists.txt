cmake_minimum_required(VERSION 3.25)
project(WarEraAnimator LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- installed with pacman ----
# sudo pacman -S --needed sdl3 nlohmann-json spdlog libglvnd
set(OpenGL_GL_PREFERENCE LEGACY)  # one libGL.so that has everything Skia asks for
find_package(OpenGL REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)

# sudo pacman -S --needed curl libsecret
find_package(CURL REQUIRED)
pkg_check_modules(libsecret REQUIRED IMPORTED_TARGET libsecret-1)

# ---- skia-static from the AUR ----
# Its skia.pc leaves out some libraries, so they are listed here.
pkg_check_modules(skia_deps REQUIRED IMPORTED_TARGET
        freetype2 fontconfig harfbuzz expat libpng libjpeg libwebp libwebpdemux zlib)
find_library(skia_library NAMES skia REQUIRED)
find_path(skia_include_dir NAMES include/core/SkCanvas.h REQUIRED)

add_library(skia STATIC IMPORTED)
set_target_properties(skia PROPERTIES
        IMPORTED_LOCATION "${skia_library}"
        INTERFACE_INCLUDE_DIRECTORIES "${skia_include_dir}")
# The AUR package is a release build. Keep Skia's headers in release mode too,
# or a Debug build of the editor can disagree with the library.
target_compile_definitions(skia INTERFACE SK_RELEASE)
target_link_libraries(skia INTERFACE
        PkgConfig::skia_deps OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS})

# ---- ImGui and its add-ons, downloaded by CMake ----
include(FetchContent)

FetchContent_Declare(imgui_source              # Dear ImGui, docking branch
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.93.1-docking
        GIT_SHALLOW TRUE)
FetchContent_Declare(imcurve_source            # curve editor
        GIT_REPOSITORY https://github.com/jsoulier/imcurve.git
        GIT_TAG b1b2dce9461358bfdc5d446ad0f582d99fadd0b9
        GIT_SUBMODULES ""                      # skip its own copies of SDL and ImGui
        SYSTEM)                                # and keep its warnings out of your build
FetchContent_MakeAvailable(imgui_source imcurve_source)

add_library(imgui STATIC
        ${imgui_source_SOURCE_DIR}/imgui.cpp
        ${imgui_source_SOURCE_DIR}/imgui_demo.cpp
        ${imgui_source_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_source_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_source_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_source_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
        ${imgui_source_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC
        ${imgui_source_SOURCE_DIR}
        ${imgui_source_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3 ${CMAKE_DL_LIBS})

# ---- the animation code and the project file: no window and no drawing, so it can be tested alone ----
file(GLOB animation_sources CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/animation/*.cpp)
add_library(animation STATIC ${animation_sources})
target_include_directories(animation PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(animation PUBLIC nlohmann_json::nlohmann_json)
target_compile_options(animation PRIVATE -Wall -Wextra -O2)  # also in a Debug build: planning a group must be quick

enable_testing()
add_executable(animation_tests tests/animation_tests.cpp)
target_link_libraries(animation_tests PRIVATE animation)
add_test(NAME animation COMMAND animation_tests)
add_executable(march_tests tests/march_tests.cpp)
target_link_libraries(march_tests PRIVATE animation)
add_test(NAME march COMMAND march_tests)
add_executable(path_tests tests/path_tests.cpp)
target_link_libraries(path_tests PRIVATE animation)
add_test(NAME path COMMAND path_tests)
add_executable(timing_tests tests/timing_tests.cpp)
target_link_libraries(timing_tests PRIVATE animation)
add_test(NAME timing COMMAND timing_tests)
add_executable(war_tests tests/war_tests.cpp)
target_link_libraries(war_tests PRIVATE animation)
add_test(NAME war COMMAND war_tests)
add_executable(control_tests tests/control_tests.cpp src/editor/settings.cpp src/editor/hotkeys.cpp src/editor/autosave.cpp src/editor/report.cpp)
target_link_libraries(control_tests PRIVATE animation imgui)
add_test(NAME control COMMAND control_tests)
add_executable(rules_tests tests/rules_tests.cpp)
target_link_libraries(rules_tests PRIVATE animation)
add_test(NAME rules COMMAND rules_tests)
add_executable(time_tests tests/time_tests.cpp)
target_link_libraries(time_tests PRIVATE animation)
add_test(NAME time COMMAND time_tests)
add_executable(attack_tests tests/attack_tests.cpp)
target_link_libraries(attack_tests PRIVATE animation)
add_test(NAME attack COMMAND attack_tests)
add_executable(base_tests tests/base_tests.cpp)
target_link_libraries(base_tests PRIVATE animation)
add_test(NAME base COMMAND base_tests)

# ---- the editor: every other .cpp under src/ ----
file(GLOB_RECURSE editor_sources CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM editor_sources ${animation_sources})
add_executable(editor ${editor_sources})
target_include_directories(editor PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_options(editor PRIVATE -Wall -Wextra)
target_compile_definitions(editor PRIVATE ASSETS_FOLDER="${CMAKE_SOURCE_DIR}/assets")  # flags and the map's font
target_link_libraries(editor PRIVATE
        animation imgui imcurve::imcurve skia
        CURL::libcurl PkgConfig::libsecret spdlog::spdlog)
