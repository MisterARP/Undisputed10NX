cmake_minimum_required(VERSION 3.20)
project(undisputednx C CXX)
set(CMAKE_CXX_STANDARD 17)

# RUNTIME_ONLY: build just the game-free runtime archive for the web installer (CI), which links it
# with the player's recompiled code in the browser. Otherwise: the full .nro from GEN_DIR.
option(RUNTIME_ONLY "Build only libundisputednx_runtime.a (no game code)" OFF)
if(NOT RUNTIME_ONLY)
    # Output of the installer's recompile step (game-derived code: never commit)
    set(GEN_DIR "${CMAKE_SOURCE_DIR}/work/gen" CACHE PATH "Generated sources")
    include(${GEN_DIR}/sources.cmake)
    foreach(ov adhoc topmenu ingame1p cafcareer)
        include(${GEN_DIR}/sources_${ov}.cmake)
    endforeach()
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# version shown in the log: short commit hash (+ "-mod" with local changes)
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE UNX_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git status --porcelain --untracked-files=no WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE UNX_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(UNX_HASH)
  if(UNX_DIRTY)
    set(UNX_HASH "${UNX_HASH}-mod")
  endif()
  add_compile_definitions(TKDR_GIT_HASH="${UNX_HASH}")
endif()

file(GLOB HLE_SOURCES runtime/hle/*.c runtime/hle/*.cpp runtime/gpu/*.c runtime/ui/*.cpp)

set(IMGUI third_party/imgui)
add_library(imgui STATIC ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp
            ${IMGUI}/imgui_widgets.cpp ${IMGUI}/backends/imgui_impl_sdl2.cpp
            ${IMGUI}/backends/imgui_impl_sdlrenderer2.cpp ${IMGUI}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${IMGUI})

file(GLOB AT3_SOURCES third_party/at3_standalone/*.cpp)
add_library(at3 STATIC ${AT3_SOURCES})
target_include_directories(at3 PUBLIC third_party/at3_standalone PRIVATE third_party/at3_standalone/shim)

find_package(PkgConfig REQUIRED)
pkg_check_modules(NX_SDL2 REQUIRED sdl2)
pkg_check_modules(NX_GLESV2 REQUIRED glesv2)
pkg_check_modules(NX_FFMPEG REQUIRED libavcodec libavutil)  # H.264 movies (devkitPro switch-ffmpeg)
target_compile_definitions(imgui PRIVATE IMGUI_IMPL_OPENGL_ES3 IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)
target_include_directories(imgui PRIVATE ${NX_SDL2_INCLUDE_DIRS} ${NX_GLESV2_INCLUDE_DIRS})

list(APPEND HLE_SOURCES nx/switch/switch_platform.c nx/switch/switch_crash.c nx/switch/switch_diag.c
     nx/switch/switch_pad.c nx/switch/switch_prof.c nx/game/ufc_game.c nx/game/overlays.c)
if(RUNTIME_ONLY)
    add_library(undisputednx_runtime STATIC runtime/main.c runtime/interp.c runtime/vfpu.c runtime/frontend.c runtime/perf_opts.c
                ${HLE_SOURCES})
    target_link_libraries(undisputednx_runtime PRIVATE at3 imgui)
    target_include_directories(undisputednx_runtime PRIVATE runtime runtime/gpu nx/switch nx/game
                               ${NX_SDL2_INCLUDE_DIRS} ${NX_GLESV2_INCLUDE_DIRS} ${NX_FFMPEG_INCLUDE_DIRS})
    target_compile_options(undisputednx_runtime PRIVATE -fwrapv -fno-strict-aliasing -fsigned-char
                           -ffp-contract=off -Wno-unused-label -Wno-unused-variable)
    target_compile_definitions(undisputednx_runtime PRIVATE SAVE100_DIR="${CMAKE_SOURCE_DIR}/assets/save100/ULES014100000")
    set_property(SOURCE runtime/hle/save100.c APPEND PROPERTY OBJECT_DEPENDS
                 ${CMAKE_SOURCE_DIR}/assets/save100/ULES014100000/SYSTEM.BIN)
    # hbmenu metadata for the installer (the page builds the .nro with it; the player may add an icon)
    nx_generate_nacp(OUTPUT ${CMAKE_BINARY_DIR}/undisputednx.nacp
                     NAME "UFC Undisputed 2010" AUTHOR "THQ" VERSION "1.0.0")
    add_custom_target(undisputednx_nacp ALL DEPENDS ${CMAKE_BINARY_DIR}/undisputednx.nacp)
    target_compile_options(at3 PRIVATE -fsigned-char)
    target_compile_options(imgui PRIVATE -fsigned-char)
    return()
endif()
add_executable(undisputednx runtime/main.c runtime/interp.c runtime/vfpu.c runtime/frontend.c runtime/perf_opts.c ${HLE_SOURCES}
               ${GENERATED_SOURCES} ${GENERATED_SOURCES_ADHOC} ${GENERATED_SOURCES_TOPMENU}
               ${GENERATED_SOURCES_INGAME1P} ${GENERATED_SOURCES_CAFCAREER})
target_include_directories(undisputednx PRIVATE runtime runtime/gpu nx/switch nx/game ${GEN_DIR}
                           ${NX_SDL2_INCLUDE_DIRS} ${NX_GLESV2_INCLUDE_DIRS} ${NX_FFMPEG_INCLUDE_DIRS})
target_link_libraries(undisputednx PRIVATE at3 imgui ${NX_FFMPEG_LDFLAGS} ${NX_SDL2_LDFLAGS} ${NX_GLESV2_LDFLAGS}
                      EGL glapi drm_nouveau stdc++ nx pthread m)
# the 100% save built into the .nro (runtime/hle/save100.c)
target_compile_definitions(undisputednx PRIVATE SAVE100_DIR="${CMAKE_SOURCE_DIR}/assets/save100/ULES014100000")
option(VFPU_VERIFY "Re-run natively translated VFPU instructions in the interpreter and log differences" OFF)
if(VFPU_VERIFY)
  target_compile_definitions(undisputednx PRIVATE VFPU_VERIFY)
endif()
set_property(SOURCE runtime/hle/save100.c APPEND PROPERTY OBJECT_DEPENDS
             ${CMAKE_SOURCE_DIR}/assets/save100/ULES014100000/SYSTEM.BIN)
# generated code relies on wrapping arithmetic and unaligned memcpy
target_compile_options(undisputednx PRIVATE -fwrapv -fno-strict-aliasing -fsigned-char -ffp-contract=off
                       -Wno-unused-label -Wno-unused-variable)
target_compile_options(at3 PRIVATE -fsigned-char)
target_compile_options(imgui PRIVATE -fsigned-char)

# hbmenu metadata. The icon is the player's own 256x256 JPEG (box art is not part of the repository):
# put it at work/icon.jpg, or pass -DUNX_ICON=<path>; without one the default homebrew icon is used.
set(UNX_TITLE "UFC Undisputed 2010" CACHE STRING "Title shown in hbmenu")
set(UNX_AUTHOR "THQ" CACHE STRING "Author shown in hbmenu")
set(UNX_VERSION "1.0.0" CACHE STRING "Version shown in hbmenu")
set(UNX_ICON "${CMAKE_SOURCE_DIR}/work/icon.jpg" CACHE FILEPATH "256x256 JPEG icon for hbmenu")
nx_generate_nacp(OUTPUT ${CMAKE_BINARY_DIR}/undisputednx.nacp
                 NAME "${UNX_TITLE}" AUTHOR "${UNX_AUTHOR}" VERSION "${UNX_VERSION}")
if(EXISTS "${UNX_ICON}")
  nx_create_nro(undisputednx_nro TARGET undisputednx OUTPUT ${CMAKE_BINARY_DIR}/undisputednx.nro
                NACP ${CMAKE_BINARY_DIR}/undisputednx.nacp ICON "${UNX_ICON}")
else()
  nx_create_nro(undisputednx_nro TARGET undisputednx OUTPUT ${CMAKE_BINARY_DIR}/undisputednx.nro
                NACP ${CMAKE_BINARY_DIR}/undisputednx.nacp)
endif()
