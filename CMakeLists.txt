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
rexglue_project(dcc OUTPUT_DIR generated/default)

# Host sources. src/main.cpp stays on the executable.
set(DCC_HOST_SOURCES
    src/dcc_hooks.cpp
    # Avatares (XamAvatar* + LDI*), adaptado do Kixenia
    src/avatar/xam_avatar_exports.cpp
    src/avatar/xam_avatar_assets.cpp
    src/avatar/lzx_frame.cpp)

# libmspack (LGPL 2.1): só o decodificador LZX, para LDI* e os assets de avatar
add_library(dcc_mspack STATIC thirdparty/mspack/lzxd.c thirdparty/mspack/system.c)
target_include_directories(dcc_mspack PUBLIC thirdparty/mspack)
set_target_properties(dcc_mspack PROPERTIES POSITION_INDEPENDENT_CODE ON)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(dcc_common OBJECT ${DCC_HOST_SOURCES})
rexglue_setup_host_library(dcc_common)
target_include_directories(dcc_common PRIVATE src/avatar)
target_link_libraries(dcc_common PRIVATE dcc_mspack)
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
target_link_libraries(dcc PRIVATE dcc_common dcc_mspack)
