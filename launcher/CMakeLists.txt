# nacho-recomp's launcher: prepares the game files, builds the port and starts it.
#
# A project of its own, apart from the port's: it needs neither ReXGlue nor the
# game, so it builds anywhere, and on GitHub for the releases. It uses SDL3 and
# Dear ImGui, the versions ReXGlue v0.13.0 uses: the copies in
# rexglue-sdk/thirdparty when the port's folder has the SDK's source, otherwise
# downloaded when it is configured. Other copies can be given with
# -DFETCHCONTENT_SOURCE_DIR_SDL3=<dir> -DFETCHCONTENT_SOURCE_DIR_IMGUI=<dir>
# (relative to the port's folder).
#
# On Windows, after . .\dev-shell.ps1, from this folder:
#   cmake --preset win-amd64
#   cmake --build --preset win-amd64
#   .\out\win-amd64\nacho-launcher.exe
#
# The work itself is in py/nacho_setup.py, which the launcher runs.

cmake_minimum_required(VERSION 3.25)
project(nacho_launcher LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# One .exe that runs without the Visual C++ runtime installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
set(PORT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

# The SDK's copies of SDL3 and ImGui, when they are there; paths given relative
# to the port's folder.
set(SDK_THIRDPARTY ${PORT_DIR}/rexglue-sdk/thirdparty)
if(NOT FETCHCONTENT_SOURCE_DIR_SDL3 AND EXISTS ${SDK_THIRDPARTY}/sdl3/CMakeLists.txt)
  set(FETCHCONTENT_SOURCE_DIR_SDL3 ${SDK_THIRDPARTY}/sdl3)
endif()
if(NOT FETCHCONTENT_SOURCE_DIR_IMGUI AND EXISTS ${SDK_THIRDPARTY}/imgui/imgui.h)
  set(FETCHCONTENT_SOURCE_DIR_IMGUI ${SDK_THIRDPARTY}/imgui)
endif()
foreach(dep SDL3 IMGUI)
  if(FETCHCONTENT_SOURCE_DIR_${dep} AND NOT IS_ABSOLUTE "${FETCHCONTENT_SOURCE_DIR_${dep}}")
    get_filename_component(FETCHCONTENT_SOURCE_DIR_${dep} "${FETCHCONTENT_SOURCE_DIR_${dep}}"
                           ABSOLUTE BASE_DIR "${PORT_DIR}")
  endif()
endforeach()

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.14
  GIT_SHALLOW TRUE)
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.92.5
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(SDL3 imgui)

add_library(launcher_imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(launcher_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(launcher_imgui PUBLIC SDL3::SDL3-static)

# The avatars in 3D: the port's own avatar code (src/avatar, from Kixenia, BSD),
# built without ReXGlue, and the LZX decoder of libmspack (LGPL 2.1) that the
# avatar parts are packed with.
add_library(launcher_mspack STATIC ${PORT_DIR}/thirdparty/mspack/lzxd.c
                                   ${PORT_DIR}/thirdparty/mspack/system.c)
target_include_directories(launcher_mspack PUBLIC ${PORT_DIR}/thirdparty/mspack)
if(WIN32)
  target_compile_definitions(launcher_mspack PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_library(launcher_avatar STATIC
  src/avatar_view.cpp
  ${PORT_DIR}/src/avatar/xam_avatar_assets.cpp
  ${PORT_DIR}/src/avatar/lzx_frame.cpp
  ${PORT_DIR}/src/avatar/ui/avatar_render.cpp)
target_compile_features(launcher_avatar PRIVATE cxx_std_23)
target_compile_definitions(launcher_avatar PRIVATE DCC_AVATAR_STANDALONE)
target_include_directories(launcher_avatar PUBLIC src PRIVATE ${PORT_DIR}/src/avatar)
target_link_libraries(launcher_avatar PRIVATE launcher_mspack)
if(WIN32)
  target_compile_definitions(launcher_avatar PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

# The guide's look and the fonts, shared with the port (src/ui).
add_executable(nacho-launcher WIN32
  src/main.cpp
  src/app.cpp
  src/json.cpp
  src/runner.cpp
  src/sounds.cpp
  ${PORT_DIR}/src/ui/ui_common.cpp
  ${PORT_DIR}/src/ui/guide_look.cpp)
target_include_directories(nacho-launcher PRIVATE ${PORT_DIR}/src/ui ${PORT_DIR}/thirdparty/stb)
target_link_libraries(nacho-launcher PRIVATE launcher_imgui launcher_avatar SDL3::SDL3-static)
if(WIN32)
  # windows.h without its min and max macros (std::min and std::max), as the
  # port builds with; and getenv without the CRT's warnings.
  target_compile_definitions(nacho-launcher PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN
                                                    _CRT_SECURE_NO_WARNINGS)
endif()

# The version shown in About: the port's tag and commit.
execute_process(COMMAND git describe --tags --always --dirty
                WORKING_DIRECTORY ${PORT_DIR}
                OUTPUT_VARIABLE NACHO_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT NACHO_VERSION)
  set(NACHO_VERSION "dev")
endif()
target_compile_definitions(nacho-launcher PRIVATE NACHO_VERSION="${NACHO_VERSION}")
if(MSVC)
  target_compile_options(nacho-launcher PRIVATE /W4 /utf-8)
else()
  target_compile_options(nacho-launcher PRIVATE -Wall -Wextra)
endif()
