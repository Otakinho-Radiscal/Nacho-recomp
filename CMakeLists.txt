# dcc - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(dcc LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.13.0 REQUIRED CONFIG)
endif ()
# Which game assets/default.xex is: the original release, or the one patched
# with the title update (tools/apply_title_update.py). The function addresses
# differ between the two, so each has its own manifest and generated code:
#   0.0.0.2  original      dcc_manifest.toml     -> generated/default
#   0.0.2.2  title update  dcc_tu_manifest.toml  -> generated/tu
function (dcc_xex_version xex out_var)
  set(${out_var} "" PARENT_SCOPE)
  if (NOT EXISTS "${xex}")
    return()
  endif ()
  file(READ "${xex}" head LIMIT 24 HEX)
  if (NOT head MATCHES "^58455832") # XEX2
    return()
  endif ()
  string(SUBSTRING "${head}" 40 8 count)
  math(EXPR count "0x${count}")
  if (count LESS 1)
    return()
  endif ()
  math(EXPR table_size "${count} * 8")
  file(READ "${xex}" table OFFSET 24 LIMIT ${table_size} HEX)
  math(EXPR last "${count} - 1")
  foreach (i RANGE ${last})
    math(EXPR pos "${i} * 16")
    string(SUBSTRING "${table}" ${pos} 8 key)
    if (key STREQUAL "00040006") # execution info: media ID, then the version
      math(EXPR pos "${pos} + 8")
      string(SUBSTRING "${table}" ${pos} 8 offset)
      math(EXPR offset "0x${offset} + 4")
      file(READ "${xex}" v OFFSET ${offset} LIMIT 4 HEX)
      math(EXPR major "(0x${v} >> 28) & 0xF")
      math(EXPR minor "(0x${v} >> 24) & 0xF")
      math(EXPR build "(0x${v} >> 8) & 0xFFFF")
      math(EXPR qfe "0x${v} & 0xFF")
      set(${out_var} "${major}.${minor}.${build}.${qfe}" PARENT_SCOPE)
      return()
    endif ()
  endforeach ()
endfunction ()

set(DCC_XEX "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex")
dcc_xex_version("${DCC_XEX}" DCC_XEX_VERSION)
if (EXISTS "${DCC_XEX}")
  # Applying or reverting the update reconfigures the build by itself.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DCC_XEX}")
endif ()
# DCC_TITLE_UPDATE is which title update the game has: 0 none, 1 the first
# (0.0.1.2), 2 the second (0.0.2.2). The sources pick the version's addresses by it.
if (DCC_XEX_VERSION STREQUAL "0.0.2.2")
  set(DCC_TITLE_UPDATE 2)
  rexglue_project(dcc_tu OUTPUT_DIR generated/tu)
elseif (DCC_XEX_VERSION STREQUAL "0.0.1.2")
  set(DCC_TITLE_UPDATE 1)
  rexglue_project(dcc_tu1 OUTPUT_DIR generated/tu1)
elseif (DCC_XEX_VERSION STREQUAL "" OR DCC_XEX_VERSION STREQUAL "0.0.0.2")
  set(DCC_TITLE_UPDATE 0)
  rexglue_project(dcc OUTPUT_DIR generated/default)
else ()
  message(FATAL_ERROR "assets/default.xex is version ${DCC_XEX_VERSION}; nacho-recomp knows "
                      "0.0.0.2 (the original), 0.0.1.2 (the first title update) and 0.0.2.2 "
                      "(the second)")
endif ()
if (DCC_XEX_VERSION)
  message(STATUS "Doritos Crash Course ${DCC_XEX_VERSION} (title update: ${DCC_TITLE_UPDATE})")
endif ()

# Host sources. src/main.cpp stays on the executable.
set(DCC_HOST_SOURCES
    src/autosave.cpp
    src/dcc_hooks.cpp
    src/xam/xam_ui_exports.cpp
    src/xam/xam_signin.cpp
    src/profile/profile_store.cpp
    src/profile/local_players.cpp
    src/profile/leaderboards.cpp
    src/profile/profile_picker.cpp
    src/profile/gamer_picture.cpp
    src/ui/ui_common.cpp
    src/ui/guide_look.cpp
    src/ui/game_pad.cpp
    src/ui/keyboard.cpp
    # The guide (Guide button or F1) and its sounds
    src/guide/guide.cpp
    src/guide/guide_sounds.cpp
    # Avatares (XamAvatar* + LDI*), adaptado do Kixenia
    src/avatar/xam_avatar_exports.cpp
    src/avatar/xam_avatar_assets.cpp
    src/avatar/avatar_awards.cpp
    src/avatar/lzx_frame.cpp
    # Avatar editor overlay (F6), adapted from Kixenia's
    src/avatar/ui/avatar_render.cpp
    src/avatar/ui/avatar_editor.cpp)

# libmspack (LGPL 2.1): só o decodificador LZX, para LDI* e os assets de avatar
add_library(dcc_mspack STATIC thirdparty/mspack/lzxd.c thirdparty/mspack/system.c)
target_include_directories(dcc_mspack PUBLIC thirdparty/mspack)
set_target_properties(dcc_mspack PROPERTIES POSITION_INDEPENDENT_CODE ON)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(dcc_common OBJECT ${DCC_HOST_SOURCES})
rexglue_setup_host_library(dcc_common)
target_include_directories(dcc_common PRIVATE src/avatar thirdparty/stb)
target_compile_definitions(dcc_common PRIVATE DCC_TITLE_UPDATE=${DCC_TITLE_UPDATE})
target_link_libraries(dcc_common PRIVATE dcc_mspack)
# SDL3 (the SDK's), for the battery of the controller shown in the guide.
if (TARGET SDL3::SDL3-shared)
  target_link_libraries(dcc_common PRIVATE SDL3::SDL3-shared)
  target_compile_definitions(dcc_common PRIVATE DCC_HAS_SDL3=1)
endif ()
if (WIN32)
  # getenv/fopen "inseguros" do CRT: avisos sem importância aqui
  target_compile_definitions(dcc_common PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_definitions(dcc_mspack PRIVATE _CRT_SECURE_NO_WARNINGS)
endif ()

if (WIN32)
  add_executable(dcc WIN32 src/main.cpp)
else ()
  add_executable(dcc src/main.cpp)
endif ()

rexglue_setup_target(dcc)
target_compile_definitions(dcc PRIVATE DCC_TITLE_UPDATE=${DCC_TITLE_UPDATE})
target_link_libraries(dcc PRIVATE dcc_common dcc_mspack)
if (TARGET SDL3::SDL3-shared)
  target_link_libraries(dcc PRIVATE SDL3::SDL3-shared)
endif ()
