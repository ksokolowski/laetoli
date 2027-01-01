# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Cross builds for Linux handhelds with zig's clang, on Olduvai's model; aarch64-zig.cmake and armhf-zig.cmake set the target and
# include this. glibc 2.17 is the floor, so a binary runs on any firmware PortMaster does.
#
# Two folders, both outside the tree (packaging/build_handheld_release.sh passes them):
#   -DLAETOLI_ZIG_XTOOL=<dir>    <prefix>-gcc, -g++, -ar and -ranlib, wrappers that call zig for the target
#   -DLAETOLI_ZIG_SYSROOT=<dir>  SDL2 built for the target, under usr/ (its headers and libSDL2; the device's is used at run time)
foreach(v LAETOLI_ZIG_XTOOL LAETOLI_ZIG_SYSROOT LAETOLI_ZIG_TRIPLE LAETOLI_ZIG_PREFIX LAETOLI_ZIG_PROCESSOR)
    if(DEFINED ${v} AND NOT "${${v}}" STREQUAL "")
        set(ENV{${v}} "${${v}}")  # try_compile's own runs see the environment, not these variables
    elseif(DEFINED ENV{${v}})
        set(${v} "$ENV{${v}}")
    endif()
    if(NOT DEFINED ${v} OR "${${v}}" STREQUAL "")
        message(FATAL_ERROR "Set -D${v}=...: cmake/toolchains/zig-linux.cmake says what it is")
    endif()
endforeach()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES LAETOLI_ZIG_XTOOL LAETOLI_ZIG_SYSROOT LAETOLI_ZIG_TRIPLE LAETOLI_ZIG_PREFIX
     LAETOLI_ZIG_PROCESSOR)

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR ${LAETOLI_ZIG_PROCESSOR})
set(CMAKE_C_COMPILER ${LAETOLI_ZIG_XTOOL}/${LAETOLI_ZIG_PREFIX}-gcc)
set(CMAKE_CXX_COMPILER ${LAETOLI_ZIG_XTOOL}/${LAETOLI_ZIG_PREFIX}-g++)
if(DEFINED LAETOLI_ZIG_CPU)
    set(CMAKE_C_FLAGS_INIT "-mcpu=${LAETOLI_ZIG_CPU}")
    set(CMAKE_CXX_FLAGS_INIT "-mcpu=${LAETOLI_ZIG_CPU}")
endif()
set(CMAKE_SKIP_RPATH ON)  # else the sysroot's path on the build machine is written in the program, for a folder no device has
set(CMAKE_FIND_ROOT_PATH ${LAETOLI_ZIG_SYSROOT}/usr)
set(CMAKE_PREFIX_PATH ${LAETOLI_ZIG_SYSROOT}/usr)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_AR ${LAETOLI_ZIG_XTOOL}/${LAETOLI_ZIG_PREFIX}-ar CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB ${LAETOLI_ZIG_XTOOL}/${LAETOLI_ZIG_PREFIX}-ranlib CACHE FILEPATH "" FORCE)
foreach(lang C CXX)
    set(CMAKE_${lang}_COMPILER_AR ${CMAKE_AR} CACHE FILEPATH "" FORCE)
    set(CMAKE_${lang}_COMPILER_RANLIB ${CMAKE_RANLIB} CACHE FILEPATH "" FORCE)
endforeach()
