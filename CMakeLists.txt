# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.21)
project(laetoli VERSION 0.5.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(LAETOLI_SANITIZE "ASan and fatal UBSan" OFF)
option(LAETOLI_WERROR "Treat compiler warnings as errors" OFF)
option(LAETOLI_FUZZ "Build the decoders' fuzzer: needs LLVM's clang and LAETOLI_SANITIZE" OFF)
option(LAETOLI_STATIC_SDL "Link SDL2 in, from a static build of it: the macOS release, whose app then carries no library" OFF)
# MSVC, the Windows build: the static runtime, so no VC++ redistributable; windows.h without min and max.
if(MSVC)
  # /wd5030: [[gnu::noinline]] is for armhf's code, and an attribute for another compiler is ignored, as the standard says.
  add_compile_options(/W3 /permissive- /EHsc /utf-8 /wd5030)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  # The 8 MB stack Linux and macOS give: Windows' 1 MB overflowed on Enhanced's level summary (0xC00000FD), as the
  # frames on its path keep whole pages, 64 KB to 330 KB each.
  add_link_options(/STACK:8388608)
  set(LAETOLI_NO_CONTRACT "")  # MSVC's /fp:precise doesn't contract a*b+c
  set(LAETOLI_QUIET /w)
else()
  add_compile_options(-Wall -Wextra)
  set(LAETOLI_NO_CONTRACT -ffp-contract=off)
  set(LAETOLI_QUIET -w)
endif()
if(LAETOLI_WERROR)
  add_compile_options($<IF:$<CXX_COMPILER_ID:MSVC>,/WX,-Werror>)
endif()
if(LAETOLI_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
enable_testing()

# The build ID: regenerated on every build, and once now so the file exists before the first.
find_package(Git QUIET)
set(LAETOLI_BUILD_ID_ARGS -DSRC_DIR=${CMAKE_SOURCE_DIR} -DOUT=${CMAKE_BINARY_DIR}/generated/build_id.cpp -DGIT=${GIT_EXECUTABLE} -DVERSION=${PROJECT_VERSION})
execute_process(COMMAND ${CMAKE_COMMAND} ${LAETOLI_BUILD_ID_ARGS} -P ${CMAKE_SOURCE_DIR}/cmake/build_id.cmake)
add_custom_target(laetoli_build_id
    COMMAND ${CMAKE_COMMAND} ${LAETOLI_BUILD_ID_ARGS} -P ${CMAKE_SOURCE_DIR}/cmake/build_id.cmake
    BYPRODUCTS ${CMAKE_BINARY_DIR}/generated/build_id.cpp
    VERBATIM)

set(FORMATS_SOURCES src/formats/sqz.cpp src/formats/lzr_coder.cpp src/formats/lzr_pack.cpp src/formats/lzr_unpack.cpp)
set(CORE_SOURCES src/core/rng.cpp src/core/sha256.cpp src/core/program_layout.cpp src/core/game_files.cpp)
set(SYSTEMS_SOURCES src/systems/boss.cpp src/systems/glider.cpp src/systems/sparkles.cpp src/systems/enemy_spawns.cpp src/systems/breakable_blocks.cpp src/systems/pickups_taken.cpp src/systems/motif_screen.cpp src/systems/screens.cpp src/systems/sound_player.cpp src/systems/sound_render.cpp src/systems/sound_effects.cpp src/systems/player_motion.cpp src/systems/draw_tiles.cpp src/systems/draw_frame.cpp src/systems/level_end.cpp src/systems/life_lost.cpp src/systems/map_screen.cpp src/systems/level.cpp src/systems/demo.cpp src/systems/keyboard.cpp src/systems/frame.cpp src/systems/warps.cpp src/systems/player.cpp src/systems/player_tiles.cpp src/systems/camera.cpp src/systems/platforms.cpp src/systems/text_page.cpp src/systems/year_screen.cpp src/systems/colour_fades.cpp src/systems/end_screens.cpp src/systems/enemies.cpp src/systems/special_enemies.cpp src/systems/roaming_enemies.cpp src/systems/rising_walls.cpp src/systems/contact.cpp src/systems/pickups.cpp src/systems/sprites.cpp src/systems/pickup_trace.cpp src/systems/scene_draw.cpp src/systems/scene_layers.cpp src/systems/backdrop_fill.cpp src/systems/fill_recipes.cpp src/systems/scene_elements.cpp src/systems/scene_edges.cpp src/systems/scene_tiles.cpp)

add_library(laetoli_formats STATIC ${FORMATS_SOURCES})
target_include_directories(laetoli_formats PUBLIC src)
add_library(laetoli_core STATIC ${CORE_SOURCES})
target_link_libraries(laetoli_core PUBLIC laetoli_formats)
add_library(laetoli_systems STATIC ${SYSTEMS_SOURCES})
target_link_libraries(laetoli_systems PUBLIC laetoli_core)

# The bundled HD faces travel beside the binary, as they do in the release.
foreach(font Goldman-Bold.ttf Goldman-Regular.ttf Goldman-OFL.txt)
  configure_file(${CMAKE_SOURCE_DIR}/assets/fonts/${font} ${CMAKE_BINARY_DIR}/fonts/${font} COPYONLY)
endforeach()

find_package(SDL2 REQUIRED)
set(LAETOLI_SDL2 SDL2::SDL2)
if(LAETOLI_STATIC_SDL)
  if(NOT TARGET SDL2::SDL2-static)
    message(FATAL_ERROR "LAETOLI_STATIC_SDL: the SDL2 found has no static library (packaging/build_universal_sdl2.sh makes one)")
  endif()
  set(LAETOLI_SDL2 SDL2::SDL2-static)
endif()
add_library(laetoli_presentation STATIC src/presentation/audio_output.cpp src/presentation/hd_text.cpp src/presentation/presenter.cpp src/presentation/frame_counters.cpp src/presentation/ticker.cpp src/presentation/input/actions.cpp src/presentation/input/pad_map.cpp src/presentation/input/gamepad.cpp src/presentation/menu/menu.cpp src/presentation/menu/menu_data.cpp src/presentation/menu/menu_bone.cpp src/presentation/menu/menu_draw.cpp src/presentation/menu/note_editor.cpp src/presentation/menu/text_editor.cpp src/presentation/picture.cpp src/presentation/layered.cpp src/presentation/layered_chunks.cpp src/presentation/layered_prepare.cpp src/presentation/layered_kept.cpp src/presentation/colour_walk.cpp src/presentation/colour_look.cpp src/presentation/backdrop_tone.cpp src/presentation/recolour.cpp src/presentation/kept_budget.cpp src/presentation/layered_draw.cpp src/presentation/tally_text.cpp src/presentation/banner_text.cpp src/presentation/motion.cpp src/presentation/pan_strip.cpp src/presentation/close_in.cpp src/presentation/side_fill.cpp src/presentation/enhance/parallel_rows.cpp src/presentation/enhance/pixel_scalers.cpp src/presentation/enhance/mmpx.cpp src/presentation/enhance/omniscale.cpp src/presentation/enhance/xbrf.cpp src/presentation/enhance/xbrf_hwdiv.cpp src/presentation/enhance/xbrf_patterns.cpp src/presentation/enhance/cpu_kernels.cpp src/presentation/enhance/upscale.cpp)
# OmniScale is float arithmetic: a*b+c kept unfused, so every platform rounds alike and its pins hold.
set_source_files_properties(src/presentation/enhance/omniscale.cpp PROPERTIES COMPILE_OPTIONS "${LAETOLI_NO_CONTRACT}")
set_source_files_properties(src/presentation/enhance/xbrf.cpp PROPERTIES COMPILE_OPTIONS "${LAETOLI_NO_CONTRACT}")
# xBRF's second copy (src/presentation/enhance/cpu_kernels.hpp): with hardware divide where the toolchain file names the flags, the
# armhf one; built everywhere, so the tests hold the two copies the same.
if(LAETOLI_HWDIV_CPU_FLAGS)
    set_source_files_properties(src/presentation/enhance/xbrf_hwdiv.cpp PROPERTIES COMPILE_OPTIONS "${LAETOLI_HWDIV_CPU_FLAGS};-ffp-contract=off")
    target_compile_definitions(laetoli_presentation PRIVATE LAETOLI_HWDIV_KERNELS=1)
else()
    set_source_files_properties(src/presentation/enhance/xbrf_hwdiv.cpp PROPERTIES COMPILE_OPTIONS "${LAETOLI_NO_CONTRACT}")
endif()
find_package(Threads REQUIRED)
target_include_directories(laetoli_presentation SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/stb)
target_link_libraries(laetoli_presentation PUBLIC laetoli_core laetoli_systems ${LAETOLI_SDL2} Threads::Threads)
# main() stays main() on Windows, where SDL.h would rename it for SDL2main.
target_compile_definitions(laetoli_presentation PUBLIC SDL_MAIN_HANDLED)

add_executable(laetoli ${CMAKE_BINARY_DIR}/generated/build_id.cpp src/app/main.cpp src/app/process_start.cpp src/app/dev_traces.cpp src/app/options.cpp src/app/session.cpp src/app/session_keep.cpp src/app/save_file.cpp src/app/level_run.cpp src/app/end_of_game.cpp src/app/key_log.cpp src/app/play_loop.cpp src/app/game_menu.cpp src/app/menu_orders.cpp src/app/scene_check.cpp src/app/about.cpp src/app/game_folder.cpp src/app/notice.cpp src/app/bug_report.cpp src/app/settings.cpp src/app/timedemo.cpp src/app/enhanced_view.cpp src/app/enhanced_pages.cpp src/app/enhanced_ahead.cpp src/app/enhanced_walk.cpp src/app/enhanced_wipe.cpp src/app/window_play.cpp src/app/play_fonts.cpp src/app/replay_hashes.cpp)
add_dependencies(laetoli laetoli_build_id)
target_include_directories(laetoli PRIVATE src)
target_link_libraries(laetoli PRIVATE laetoli_presentation)
# The VC package's SDL2 is a DLL: beside the game and the tests, so both run where they're built.
if(WIN32)
  target_link_libraries(laetoli PRIVATE ole32 shell32 uuid)
  # The icon and version Explorer shows, and the manifest that makes paths UTF-8 (packaging/windows/laetoli.manifest says why).
  enable_language(RC)
  set(LAETOLI_ICO_PATH ${CMAKE_SOURCE_DIR}/assets/icon/laetoli.ico)
  configure_file(${CMAKE_SOURCE_DIR}/packaging/windows/laetoli.rc.in ${CMAKE_BINARY_DIR}/laetoli.rc @ONLY)
  target_sources(laetoli PRIVATE ${CMAKE_BINARY_DIR}/laetoli.rc ${CMAKE_SOURCE_DIR}/packaging/windows/laetoli.manifest)
  add_custom_command(TARGET laetoli POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:laetoli>
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> ${CMAKE_BINARY_DIR}/tests)
endif()
# zig cross builds (the handhelds): glibc's memset/memcpy/memmove/memcmp/bcmp, not the compiler runtime's (src/app/glibc_mem.c says
# why). scripts/check_glibc_mem.sh holds a handheld binary to it.
if(DEFINED LAETOLI_ZIG_TRIPLE AND LAETOLI_ZIG_TRIPLE MATCHES "-linux-gnu")
    target_sources(laetoli PRIVATE src/app/glibc_mem.c)
    set_source_files_properties(src/app/glibc_mem.c PROPERTIES COMPILE_OPTIONS "-fno-builtin")
endif()

add_custom_target(tools)
add_subdirectory(tests)

# Narrowing, where bytes from a file become numbers. Only here: below this the program's own arithmetic wraps on purpose.
if(NOT MSVC)
  target_compile_options(laetoli_formats PRIVATE -Wconversion -Wno-sign-conversion)
endif()

if(LAETOLI_FUZZ)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    message(FATAL_ERROR "LAETOLI_FUZZ needs LLVM's clang: Apple's has no libFuzzer")
  endif()
  if(NOT LAETOLI_SANITIZE)
    message(FATAL_ERROR "LAETOLI_FUZZ needs LAETOLI_SANITIZE, or the decoders aren't checked")
  endif()
  add_executable(fuzz_formats tests/fuzz/fuzz_formats.cpp)
  target_compile_options(fuzz_formats PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzz_formats PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzz_formats PRIVATE laetoli_formats)
  target_include_directories(fuzz_formats PRIVATE src)
  # The decoders are what need libFuzzer's coverage hooks, or it mutates blind.
  target_compile_options(laetoli_formats PRIVATE -fsanitize=fuzzer-no-link)
endif()
