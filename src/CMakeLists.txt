cmake_minimum_required(VERSION 3.16)

project(doomlegacy C CXX)

# Default to Release build if not specified
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Setting build type to 'Release' as none was specified.")
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the type of build." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

option(BUILD_TESTING "Build tests" ON)
option(ENABLE_IWYU "Run Include-what-you-use on new interface headers" OFF)

# IWYU (Include What You Use) — only available if explicitly enabled
# and only runs on interface headers in CI, not blocking for local dev
find_program(IWYU_COMMAND NAMES include-what-you-use iwyu)
if(IWYU_COMMAND AND ENABLE_IWYU)
  message(STATUS "IWYU found: ${IWYU_COMMAND}")
  set(CMAKE_CXX_INCLUDE_WHAT_YOU_USE "${IWYU_COMMAND};--transitive")
else()
  message(STATUS "IWYU not enabled or not found (found: ${IWYU_COMMAND})")
endif()

# Global include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include_stubs
    ${CMAKE_SOURCE_DIR}/tnl
)

# Global compile options
# Workaround for GCC 13+ / MinGW intrinsics conflicts
add_compile_definitions(_XSAVEINTRIN_H_INCLUDED _CPUID_H_INCLUDED _XGETBV_DEFINED WIN32_LEAN_AND_MEAN NOMINMAX)
add_compile_definitions(SDL)
# The old OpenTNL types are still named in the engine. TNL_STUB_BUILD compiles those names
# as empty stand-ins. The game network is ENet (see net/ and lnet); nothing else is required
# to build or run it.
add_compile_definitions(TNL_STUB_BUILD)
# Math constants (M_PI not in C++11 by default)
add_compile_definitions(_USE_MATH_DEFINES)

# Set C++ standard
# Use C++11 to avoid std::byte (introduced in C++17)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Suppress warnings for legacy code
add_compile_options(-fpermissive -w)

# Doom's fixed point numbers and angles overflow on purpose and expect to wrap around, which C++
# leaves undefined.  (UBSan then does not report signed overflow.)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fwrapv)
endif()

# Stack hardening: insert canaries on functions with buffers; abort on overflow
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fstack-protector-strong)
    # _FORTIFY_SOURCE=2 requires optimisation; skip in Debug to avoid spurious warnings
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_compile_options(-D_FORTIFY_SOURCE=2)
    endif()
    if(UNIX AND NOT APPLE)
        add_link_options(-Wl,-z,relro -Wl,-z,now)
    endif()
endif()

set(CMAKE_ALLOW_LOOSE_LOOP_CONSTRUCTS TRUE)
set(EXECUTABLE_OUTPUT_PATH ${PROJECT_BINARY_DIR})
if(WIN32)
  set(LIBRARY_OUTPUT_PATH ${PROJECT_BINARY_DIR})
endif()

if(PROJECT_BINARY_DIR STREQUAL PROJECT_SOURCE_DIR)
   message(FATAL_ERROR "In-tree build attempt detected, aborting. Set your build dir outside your source dir, delete CMakeCache.txt from source root and try again.")
endif()

set(DL_VERSION_MAJOR "1")
set(DL_VERSION_MINOR "9")
set(DL_VERSION_PATCH "9")
set(DL_VERSION "${DL_VERSION_MAJOR}.${DL_VERSION_MINOR}.${DL_VERSION_PATCH}")

# External libraries. First SDL3 and SDL3_mixer.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL3 REQUIRED sdl3)
pkg_check_modules(SDL3MIXER REQUIRED sdl3-mixer)
link_directories(${SDL3_LIBRARY_DIRS} ${SDL3MIXER_LIBRARY_DIRS})
include_directories(${SDL3_INCLUDE_DIRS} ${SDL3MIXER_INCLUDE_DIRS})
set(HAVE_MIXER 1)

# FreeType for TrueType font support
option(USE_TTF "Enable TrueType font support" ON)
if(USE_TTF STREQUAL "ON")
    pkg_check_modules(FREETYPE freetype2)
    if(FREETYPE_FOUND)
        set(HAVE_TTF 1)
        add_compile_definitions(HAVE_TTF)
        include_directories(${FREETYPE_INCLUDE_DIRS})
        if(FREETYPE_LIBRARY_DIRS)
            link_directories(${FREETYPE_LIBRARY_DIRS})
        endif()
        message(STATUS "FreeType found, TrueType fonts enabled")
    else()
        message(STATUS "FreeType not found, TrueType fonts disabled")
    endif()
endif()
# OpenGL
# USE_GLES builds the phones' OpenGL ES renderer for Linux too, where it can be tested and its errors seen.
option(USE_GLES "Draw with OpenGL ES 3, as on Android" ${ANDROID})
if(USE_GLES)
    add_compile_definitions(DL_GLES)
    # OpenGL ES 3, with the desktop calls the renderer still uses filled in by
    # android/gles_compat.cpp. See docs/android.md.
    add_library(gles_compat STATIC android/gles_compat.cpp)
    target_include_directories(gles_compat PUBLIC ${CMAKE_SOURCE_DIR}/android/include
                                                 ${CMAKE_SOURCE_DIR}/android)
    if(ANDROID)
        set(OPENGL_LIBRARIES gles_compat GLESv3 EGL)
    else()
        set(OPENGL_LIBRARIES gles_compat GLESv2)
    endif()
    set(OPENGL_INCLUDE_DIR ${CMAKE_SOURCE_DIR}/android/include)
    include_directories(${CMAKE_SOURCE_DIR}/android)
    # before SDL's own copy of gl.h
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-include> $<$<COMPILE_LANGUAGE:CXX>:GL/glew.h>)
else()
    find_package(OpenGL REQUIRED)
endif()
if(ANDROID)
    # char has no sign on ARM, and the game counts on one
    add_compile_options(-fsigned-char)
endif()
include_directories(${OPENGL_INCLUDE_DIR})

# GLEW
# GLEW >= 2.2 ships a config-mode package that only exports the imported
# targets GLEW::glew / GLEW::glew_s and never sets the legacy GLEW_LIBRARY /
# GLEW_INCLUDE_DIR variables, so referencing those leaves them NOTFOUND and
# fails the generate step. Prefer the imported target; fall back to the legacy
# variables for older module-mode GLEW packages.
if(USE_GLES)
    add_library(glew_for_android INTERFACE)
    target_include_directories(glew_for_android INTERFACE ${CMAKE_SOURCE_DIR}/android/include)
    set(GLEW_LINK_TARGET glew_for_android)
else()
    find_package(GLEW REQUIRED)
    if(TARGET GLEW::glew)
        set(GLEW_LINK_TARGET GLEW::glew)
    elseif(TARGET GLEW::glew_s)
        set(GLEW_LINK_TARGET GLEW::glew_s)
    else()
        set(GLEW_LINK_TARGET ${GLEW_LIBRARY})
    endif()
endif()
if(GLEW_INCLUDE_DIRS)
    include_directories(${GLEW_INCLUDE_DIRS})
endif()

# ZLIB
find_package(ZLIB REQUIRED)
# PNG
find_package(PNG REQUIRED)
# JPEG
find_package(JPEG REQUIRED)

# OpenAL for hardware-accelerated 3D audio
find_package(OpenAL QUIET)
if(OpenAL_FOUND)
    add_compile_definitions(HAVE_OPENAL)
    message(STATUS "OpenAL found - hardware-accelerated 3D audio enabled")
else()
    message(STATUS "OpenAL not found - using software audio")
endif()

# ENet
pkg_check_modules(ENET libenet)
if(ENET_LIBRARY_DIRS)
    link_directories(${ENET_LIBRARY_DIRS})
endif()
if(ENET_FOUND)
    include_directories(${ENET_INCLUDE_DIRS})
else()
    message(FATAL_ERROR "ENet not found!")
endif()
# Flex/Bison/Lemon needed for grammars
find_program(FLEX_EXECUTABLE NAMES flex flex.exe REQUIRED)
find_program(BISON_EXECUTABLE NAMES bison bison.exe REQUIRED)
find_program(LEMON_EXECUTABLE NAMES lemon lemon.exe REQUIRED)
message(STATUS "Flex:  ${FLEX_EXECUTABLE}")
message(STATUS "Bison: ${BISON_EXECUTABLE}")
message(STATUS "Lemon: ${LEMON_EXECUTABLE}")

add_subdirectory(audio)
add_subdirectory(video)
add_subdirectory(util)
add_subdirectory(util_base)
add_subdirectory(net)
add_subdirectory(thirdparty/zdbsp)
add_subdirectory(thirdparty/umapinfo)
add_subdirectory(engine)
add_subdirectory(grammars)
add_subdirectory(interface)

# Main executable - interface provides main()
# Get interface sources for the executable
set(INTERFACE_SOURCES
    interface/sdl/endtxt.cpp
    interface/sdl/i_cdmus.cpp
    interface/sdl/i_main.cpp
    interface/sdl/i_net.cpp
    interface/sdl/i_sound.cpp
    interface/sdl/i_system.cpp
    interface/sdl/i_pad.cpp
    interface/sdl/i_touch.cpp
    interface/sdl/i_picker.cpp
    interface/sdl/i_handover.cpp
    interface/sdl/i_video.cpp
)

# The game can be a library that a small program loads anew for each game (include/i_engine.h).  Then the
# window stays when the game changes, which those who share it need.  Steam and AppImage have one program
# file and a process that goes on, so elsewhere the game starts another one (include/i_handover.h).
if(ANDROID)
    list(APPEND INTERFACE_SOURCES interface/sdl/i_android.cpp)
endif()
option(DL_ENGINE_LIBRARY "Build the game as a library beside a small program" ${WIN32})
if(DL_ENGINE_LIBRARY)
    set(ENGINE_SOURCES ${INTERFACE_SOURCES} interface/sdl/i_engine.cpp)
    list(REMOVE_ITEM ENGINE_SOURCES interface/sdl/i_main.cpp)
    add_library(doomlegacy_game MODULE ${ENGINE_SOURCES})
    set_target_properties(doomlegacy_game PROPERTIES PREFIX "" OUTPUT_NAME doomlegacy-game
        LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR} RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
    target_link_options(doomlegacy_game PRIVATE "-Wl,--wrap=atexit" "-Wl,--wrap=__cxa_atexit")

    add_executable(doomlegacy WIN32 interface/sdl/i_launcher.cpp)
    target_compile_definitions(doomlegacy PRIVATE ENGINE_FILE="$<TARGET_FILE_NAME:doomlegacy_game>")
    target_link_libraries(doomlegacy PRIVATE ${SDL3_LIBRARIES})
    add_dependencies(doomlegacy doomlegacy_game)
    set(GAME_TARGET doomlegacy_game)
elseif(ANDROID)
    # SDL's activity loads this and calls its main
    add_library(doomlegacy SHARED ${INTERFACE_SOURCES})
    set_target_properties(doomlegacy PROPERTIES OUTPUT_NAME main)
    target_link_libraries(doomlegacy PRIVATE log android)
    set(GAME_TARGET doomlegacy)
else()
    add_executable(doomlegacy WIN32 ${INTERFACE_SOURCES})
    target_link_options(doomlegacy PRIVATE "-Wl,--export-dynamic")
    set(GAME_TARGET doomlegacy)
endif()
# Important: link order matters!
# - video must come before grammars (grammars uses Shader/ShaderProg from video)
# - Use linker groups (-Wl,--start-group ... -Wl,--end-group) to handle circular dependencies
#   between video library and OpenGL/GLEW
# Link order with groups to handle circular dependencies between libraries
# video and grammars need each other (video defines Shader classes used by grammars)
# Link order: main libraries first, then a group for interdependent libraries
# doomengine must come before video (video uses engine symbols)
# video must come before grammars (grammars uses Shader from video)
# Use linker group to handle circular dependencies between all libraries
# util must be in the group (video/grammars need cacheitem_t from util)
target_link_libraries(${GAME_TARGET} PRIVATE
    audio
    "-Wl,--start-group"
    util_base
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
)

# Workaround for multiple definition errors with dummy Shader classes
# The Shader/ShaderProg classes are compiled in both video and grammars with NO_SHADERS
target_link_options(${GAME_TARGET} PRIVATE "-Wl,--allow-multiple-definition")

# ---------------------------------------------------------------------------
# test_menu_navigation — WidgetPanel navigation logic (HandleNavKey).
# Compiled with interface sources so I_Error and other interface symbols are
# available. Links against doomlegacy to get all engine symbols.
# ---------------------------------------------------------------------------
add_executable(test_menu_navigation tests/unit/test_menu_navigation.cpp ${INTERFACE_SOURCES})
target_include_directories(test_menu_navigation PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_menu_navigation PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
)
target_link_options(test_menu_navigation PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_menu_navigation PRIVATE SDL_MAIN_HANDLED)
add_test(NAME menu_navigation COMMAND test_menu_navigation)

# ---------------------------------------------------------------------------
# test_bot_engine_gtest — the server's bots with the real GameInfo/PlayerInfo/ACBot
# (no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_bot_engine_gtest tests/unit/test_bot_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_bot_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_bot_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_bot_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_bot_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME bot_engine_gtest COMMAND test_bot_engine_gtest)

# ---------------------------------------------------------------------------
# test_attract_demo_gtest — the attract loop: a demo is not a game in progress, the menu
# ends it, and starting a demo over one is not mistaken for a real game (no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_attract_demo_gtest tests/unit/test_attract_demo_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_attract_demo_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_attract_demo_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_attract_demo_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_attract_demo_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME attract_demo_gtest COMMAND test_attract_demo_gtest)

# ---------------------------------------------------------------------------
# test_raven_demo_gtest — Heretic / Hexen demos: header, 6 byte tics and the conversion into 2x
# ticcmds (no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_raven_demo_gtest tests/unit/test_raven_demo_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_raven_demo_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_raven_demo_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_raven_demo_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_raven_demo_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME raven_demo_gtest COMMAND test_raven_demo_gtest)

# ---------------------------------------------------------------------------
# test_memsafety_engine_gtest — memory bugs found with AddressSanitizer (no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_memsafety_engine_gtest tests/unit/test_memsafety_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_memsafety_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_memsafety_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_memsafety_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_memsafety_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME memsafety_engine_gtest COMMAND test_memsafety_engine_gtest)

# ---------------------------------------------------------------------------
# test_mbfsave_engine_gtest — MBF monster counters survive a save/load round trip (no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_mbfsave_engine_gtest tests/unit/test_mbfsave_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_mbfsave_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_mbfsave_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_mbfsave_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_mbfsave_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME mbfsave_engine_gtest COMMAND test_mbfsave_engine_gtest)

# ---------------------------------------------------------------------------
# test_safecpp_engine_gtest — favorite-weapon ammo[-1] and archive Pack fallback.
# ---------------------------------------------------------------------------
add_executable(test_safecpp_engine_gtest tests/unit/test_safecpp_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_safecpp_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_safecpp_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_safecpp_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_safecpp_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME safecpp_engine_gtest COMMAND test_safecpp_engine_gtest)

# ---------------------------------------------------------------------------
# test_polyobj_morph_gtest — polyobject move/rotate/crush/link and morph (no IWAD).
# ---------------------------------------------------------------------------
add_executable(test_polyobj_morph_gtest tests/unit/test_polyobj_morph_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_polyobj_morph_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_polyobj_morph_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_polyobj_morph_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_polyobj_morph_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME polyobj_morph_gtest COMMAND test_polyobj_morph_gtest)

# ---------------------------------------------------------------------------
# test_draw16_engine_gtest — highcolor software drawers (#68, no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_draw16_engine_gtest tests/unit/test_draw16_engine_gtest.cpp tests/unit/test_dehacked_crash_gtest.cpp tests/unit/test_solid_gtest.cpp tests/unit/test_cast_gtest.cpp tests/unit/test_bend_gtest.cpp tests/unit/test_block_gtest.cpp tests/unit/test_desktop_window_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_draw16_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_draw16_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_draw16_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_draw16_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME draw16_engine_gtest COMMAND test_draw16_engine_gtest)

# ---------------------------------------------------------------------------
# test_setcontrol_engine_gtest — the setcontrol2 console command (no WAD needed).
# ---------------------------------------------------------------------------
add_executable(test_setcontrol_engine_gtest tests/unit/test_setcontrol_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_setcontrol_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_setcontrol_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_setcontrol_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_setcontrol_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME setcontrol_engine_gtest COMMAND test_setcontrol_engine_gtest)

# test_legacycvar_engine_gtest — renamed and ignored 1x cvars (no WAD needed).
add_executable(test_legacycvar_engine_gtest tests/unit/test_legacycvar_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_legacycvar_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_legacycvar_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_legacycvar_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_legacycvar_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME legacycvar_engine_gtest COMMAND test_legacycvar_engine_gtest)

# the test opens POSIX sockets itself (arpa/inet.h): not built on Windows
if(UNIX)
# ---------------------------------------------------------------------------
# test_discovery_engine_gtest — server discovery between two LNetInterface on loopback.
# ---------------------------------------------------------------------------
add_executable(test_discovery_engine_gtest tests/unit/test_discovery_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_discovery_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_discovery_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_discovery_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_discovery_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME discovery_engine_gtest COMMAND test_discovery_engine_gtest)
endif()

# ---------------------------------------------------------------------------
# test_join_engine_gtest — the join flow between a server and clients on loopback.
# ---------------------------------------------------------------------------
add_executable(test_join_engine_gtest tests/unit/test_join_engine_gtest.cpp ${INTERFACE_SOURCES})
target_include_directories(test_join_engine_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_join_engine_gtest PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
    gtest
)
target_link_options(test_join_engine_gtest PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_join_engine_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME join_engine_gtest COMMAND test_join_engine_gtest)

# ---------------------------------------------------------------------------
# test_menu_widget — Widget draw call verification via FakeRenderBackend.
# ---------------------------------------------------------------------------
add_executable(test_menu_widget tests/unit/test_menu_widget.cpp ${INTERFACE_SOURCES})
target_include_directories(test_menu_widget PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine
)
target_link_libraries(test_menu_widget PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES}
)
target_link_options(test_menu_widget PRIVATE "-Wl,--allow-multiple-definition")
target_compile_definitions(test_menu_widget PRIVATE SDL_MAIN_HANDLED)
add_test(NAME menu_widget COMMAND test_menu_widget)

# ---------------------------------------------------------------------------
# test_menu_draw — classic Menu::DrawMenu() draw-call sequence via FakeMenuBackend.
# Links against doomengine for Menu, IMenuBackend, FakeMenuBackend, menuitem_t.
# Uses i_error_stub.cpp to provide I_Error without full interface layer.
# ---------------------------------------------------------------------------
add_executable(test_menu_draw tests/unit/test_menu_draw.cpp tests/unit/i_error_stub.cpp ${INTERFACE_SOURCES})
target_include_directories(test_menu_draw PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/engine)
target_link_libraries(test_menu_draw PRIVATE
    audio
    "-Wl,--start-group"
    util
    doomengine
    video
    grammars
    net
    ${GLEW_LINK_TARGET}
    ${OPENGL_LIBRARIES}
    "-Wl,--end-group"
    ${SDL3_LIBRARIES}
    ${SDL3MIXER_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${ZLIB_LIBRARIES}
    ${PNG_LIBRARY}
    ${JPEG_LIBRARY}
    ${ENET_LIBRARIES})
target_compile_definitions(test_menu_draw PRIVATE SDL_MAIN_HANDLED)
target_link_options(test_menu_draw PRIVATE "-Wl,--allow-multiple-definition")
add_test(NAME menu_draw COMMAND test_menu_draw)

# Tests — added after all include dirs and libraries are resolved.
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
