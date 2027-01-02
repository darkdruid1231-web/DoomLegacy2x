# tests/CMakeLists.txt
# Test suite for DoomLegacy GL rendering and core systems.
#
# Tests are standalone executables with no game library linkage unless
# explicitly noted.  Run with: ctest --output-on-failure
#
# Google Test/Mock infrastructure:
# - GTest/GMock are fetched via FetchContent in tests/libraries/CMakeLists.txt
# - Mock objects (MockWad, MockSound) live in tests/libraries/
# - Interface headers live in include/interfaces/

# ---------------------------------------------------------------------------
# Test support libraries (GTest/GMock + mock objects)
# ---------------------------------------------------------------------------
add_subdirectory(libraries)

# The script tests (parity/, integration/) are Python, so that they run on every system.
find_package(Python3 COMPONENTS Interpreter)
if(NOT Python3_Interpreter_FOUND)
  set(Python3_EXECUTABLE python3)
endif()

# ---------------------------------------------------------------------------
# test_sprite_logic — pure-math replicas of sprite rendering formulas.
# Tests: rotation index, Z-clamp, frame-clamp (no game/GL deps).
# ---------------------------------------------------------------------------
add_executable(test_ui_scale unit/test_ui_scale.cpp ${CMAKE_SOURCE_DIR}/video/ui_scale.cpp)
target_include_directories(test_ui_scale PRIVATE ${CMAKE_SOURCE_DIR}/include)
add_test(NAME ui_scale COMMAND test_ui_scale)

add_executable(test_sprite_logic unit/test_sprite_logic.cpp)
target_include_directories(test_sprite_logic PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
add_test(NAME sprite_logic COMMAND test_sprite_logic)

# SDL.h (reached through many project headers) renames main() to SDL_main() on
# Windows, which makes MinGW look for WinMain.  Every test here has its own main().
add_compile_definitions(SDL_MAIN_HANDLED)

# ---------------------------------------------------------------------------
# Shared helper macro: all tests that link against util need SDL_MAIN_HANDLED
# so SDL_main.h does not rename main()→SDL_main() and trigger the MinGW
# GUI-CRT WinMain fallback.
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# test_actor — actor flag constant values.
# Links against util for fixed_t and related types.
# ---------------------------------------------------------------------------
add_executable(test_actor unit/test_actor.cpp)
target_include_directories(test_actor PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_actor util)
target_compile_definitions(test_actor PRIVATE SDL_MAIN_HANDLED)
add_test(NAME actor COMMAND test_actor)

# ---------------------------------------------------------------------------
# test_fixed_t — fixed_t arithmetic (add, sub, mul, div, precision, negative).
# Links against util_base (no interface deps needed).
# ---------------------------------------------------------------------------
add_executable(test_fixed_t unit/test_fixed_t.cpp)
target_include_directories(test_fixed_t PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_fixed_t util_base)
target_compile_definitions(test_fixed_t PRIVATE SDL_MAIN_HANDLED)
add_test(NAME fixed_t COMMAND test_fixed_t)

# ---------------------------------------------------------------------------
# test_fixed_t_gtest — Google Test version of fixed-point arithmetic tests.
# Demonstrates parameterized testing with GTest.
# ---------------------------------------------------------------------------
add_executable(test_fixed_t_gtest unit/test_fixed_t_gtest.cpp)
target_include_directories(test_fixed_t_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${SDL3_INCLUDE_DIRS}
)
target_link_libraries(test_fixed_t_gtest PRIVATE
    util_base
    gtest
    TestInterfaces
)
target_compile_definitions(test_fixed_t_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME fixed_t_gtest COMMAND test_fixed_t_gtest)

# ---------------------------------------------------------------------------
# test_compat_gtest — Boom/MBF/MBF21 compatibility state.  Characterisation
# tests taken from Doom Legacy 1.48.18 (legacy_one g_game.c); see the file
# header.  Pure logic, links util_base only.
# ---------------------------------------------------------------------------
add_executable(test_compat_gtest unit/test_compat_gtest.cpp)
target_include_directories(test_compat_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_compat_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME compat_gtest COMMAND test_compat_gtest)

# test_safe_cstr_gtest — bounds-checked C library wrappers (safe/cstr.h).
add_executable(test_safe_cstr_gtest unit/test_safe_cstr_gtest.cpp)
target_include_directories(test_safe_cstr_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_safe_cstr_gtest PRIVATE
    gtest
    gtest_main
)
add_test(NAME safe_cstr_gtest COMMAND test_safe_cstr_gtest)

# Which sound gives way when all sound channels are taken.
add_executable(test_sound_channels_gtest unit/test_sound_channels_gtest.cpp)
target_include_directories(test_sound_channels_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${SDL3_INCLUDE_DIRS}
)
target_link_libraries(test_sound_channels_gtest PRIVATE util_base gtest gtest_main)
add_test(NAME sound_channels_gtest COMMAND test_sound_channels_gtest)

# ---------------------------------------------------------------------------
# test_linedef_gtest — Doom/Boom/MBF/Legacy linedef conversion against 1.48.18.
# Reads the XDOOM lump and calls ConvertLineDef. No IWAD, no map load.
# ---------------------------------------------------------------------------
add_executable(test_linedef_gtest
    unit/test_linedef_gtest.cpp
    ${CMAKE_SOURCE_DIR}/engine/p_xlat.cpp)
target_include_directories(test_linedef_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_compile_definitions(test_linedef_gtest PRIVATE
    XDOOM_LMP="${CMAKE_SOURCE_DIR}/resources/XDOOM.lmp")
target_link_libraries(test_linedef_gtest PRIVATE gtest)
add_test(NAME linedef_gtest COMMAND test_linedef_gtest)

# ---------------------------------------------------------------------------
# test_compat_mbf_gtest — MBF dropoff / staylift / pursuit / helpfriend.
# Characterisation tests from Doom Legacy 1.48.18 (legacy_one p_map.c,
# p_enemy.c).  Pure logic, links util_base only.
# ---------------------------------------------------------------------------
add_executable(test_compat_mbf_gtest unit/test_compat_mbf_gtest.cpp)
target_include_directories(test_compat_mbf_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_compat_mbf_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME compat_mbf_gtest COMMAND test_compat_mbf_gtest)

# ---------------------------------------------------------------------------
# test_netfile_gtest — network file transfer: real client/server state machines,
# real files in a temp dir, in-memory network.  1x d_netfil.c.
# ---------------------------------------------------------------------------
add_executable(test_netfile_gtest unit/test_netfile_gtest.cpp ../util/md5.cpp)
target_include_directories(test_netfile_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_netfile_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME netfile_gtest COMMAND test_netfile_gtest)

# ---------------------------------------------------------------------------
# test_netrepair_gtest — network repair rules: checksum, fault escalation, repair
# messages, player descriptors.  1x d_clisrv.c.
# ---------------------------------------------------------------------------
add_executable(test_netrepair_gtest unit/test_netrepair_gtest.cpp)
target_include_directories(test_netrepair_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_netrepair_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME netrepair_gtest COMMAND test_netrepair_gtest)

# ---------------------------------------------------------------------------
# test_netwait_gtest — wait for players before a netgame starts.  1x d_clisrv.c 2725-2900.
# ---------------------------------------------------------------------------
add_executable(test_netwait_gtest unit/test_netwait_gtest.cpp)
target_include_directories(test_netwait_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_netwait_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME netwait_gtest COMMAND test_netwait_gtest)

# ---------------------------------------------------------------------------
# test_debug_cats_gtest — debug output categories (nothing on the screen unless switched on).
# ---------------------------------------------------------------------------
add_executable(test_debug_cats_gtest unit/test_debug_cats_gtest.cpp)
target_include_directories(test_debug_cats_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_debug_cats_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME debug_cats_gtest COMMAND test_debug_cats_gtest)

# ---------------------------------------------------------------------------
# test_botcfg_gtest — bot configuration rules.  1x b_game.c.
# ---------------------------------------------------------------------------
add_executable(test_botcfg_gtest unit/test_botcfg_gtest.cpp)
target_include_directories(test_botcfg_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_botcfg_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME botcfg_gtest COMMAND test_botcfg_gtest)

# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# test_netticcmd_gtest — the client's per-tic input packet.
# ---------------------------------------------------------------------------
add_executable(test_netticcmd_gtest unit/test_netticcmd_gtest.cpp)
target_include_directories(test_netticcmd_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_netticcmd_gtest PRIVATE
    util_base
    gtest
)
# SDL.h (pulled in by the headers) renames main to SDL_main on Windows.
target_compile_definitions(test_netticcmd_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME netticcmd_gtest COMMAND test_netticcmd_gtest)

# ---------------------------------------------------------------------------
# test_darkback_gtest: the fade behind the menus, as 1.48.18 has it
add_executable(test_darkback_gtest unit/test_darkback_gtest.cpp)
target_include_directories(test_darkback_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_darkback_gtest PRIVATE gtest gtest_main)
add_test(NAME darkback_gtest COMMAND test_darkback_gtest)

# test_menu_scroll_gtest: menus taller than the screen
add_executable(test_menu_scroll_gtest unit/test_menu_scroll_gtest.cpp)
target_include_directories(test_menu_scroll_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_menu_scroll_gtest PRIVATE gtest gtest_main)
add_test(NAME menu_scroll_gtest COMMAND test_menu_scroll_gtest)

# test_random_gtest: the simulation's fractional random numbers can be saved.
# ---------------------------------------------------------------------------
add_executable(test_random_gtest unit/test_random_gtest.cpp ${CMAKE_SOURCE_DIR}/util/m_random.cpp)
target_include_directories(test_random_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_random_gtest PRIVATE gtest)
target_compile_definitions(test_random_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME random_gtest COMMAND test_random_gtest)

# ---------------------------------------------------------------------------
# test_cmdqueue_gtest: the server's queue of a netgame player's inputs.
# ---------------------------------------------------------------------------
add_executable(test_cmdqueue_gtest unit/test_cmdqueue_gtest.cpp)
target_include_directories(test_cmdqueue_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_cmdqueue_gtest PRIVATE gtest)
target_compile_definitions(test_cmdqueue_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME cmdqueue_gtest COMMAND test_cmdqueue_gtest)

# ---------------------------------------------------------------------------
# test_ticstream_gtest: netgame tics repeated until acknowledged.
# ---------------------------------------------------------------------------
add_executable(test_ticstream_gtest unit/test_ticstream_gtest.cpp
    ${CMAKE_SOURCE_DIR}/util_base/ticstream.cpp)
target_include_directories(test_ticstream_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_ticstream_gtest PRIVATE gtest)
target_compile_definitions(test_ticstream_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME ticstream_gtest COMMAND test_ticstream_gtest)

# ---------------------------------------------------------------------------
# test_playout_gtest: when a client runs tics that arrive unevenly.
# ---------------------------------------------------------------------------
add_executable(test_playout_gtest unit/test_playout_gtest.cpp)
target_include_directories(test_playout_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_playout_gtest PRIVATE gtest)
target_compile_definitions(test_playout_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME playout_gtest COMMAND test_playout_gtest)

# ---------------------------------------------------------------------------
# test_rpc_decode_gtest — variable-length string reads fail closed when the
# packet ends early or the text does not fit. Header-only BitStream, no engine.
# ---------------------------------------------------------------------------
add_executable(test_rpc_decode_gtest unit/test_rpc_decode_gtest.cpp)
target_include_directories(test_rpc_decode_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_rpc_decode_gtest PRIVATE gtest)
add_test(NAME rpc_decode_gtest COMMAND test_rpc_decode_gtest)

# ---------------------------------------------------------------------------
# test_tables_gtest — finetangent lookups outside the table (software renderer, #68).
# ---------------------------------------------------------------------------
add_executable(test_tables_gtest unit/test_tables_gtest.cpp)
target_include_directories(test_tables_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_tables_gtest PRIVATE
    util_base
    gtest
)
# SDL.h (pulled in by the headers) renames main to SDL_main on Windows.
target_compile_definitions(test_tables_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME tables_gtest COMMAND test_tables_gtest)

# ---------------------------------------------------------------------------
# test_swdepth_gtest — software renderer framebuffer depth for scr_depth (#68).
# ---------------------------------------------------------------------------
add_executable(test_swdepth_gtest unit/test_swdepth_gtest.cpp)
target_include_directories(test_swdepth_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_swdepth_gtest PRIVATE gtest)
add_test(NAME swdepth_gtest COMMAND test_swdepth_gtest)

# ---------------------------------------------------------------------------
# test_palettecopy_gtest — the renderer's private copy of PLAYPAL.
# ---------------------------------------------------------------------------
add_executable(test_palettecopy_gtest unit/test_palettecopy_gtest.cpp)
target_include_directories(test_palettecopy_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_palettecopy_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME palettecopy_gtest COMMAND test_palettecopy_gtest)

# ---------------------------------------------------------------------------
# test_netserver_gtest — server settings rules (sv_name, sv_maxplayers, join checks).
# ---------------------------------------------------------------------------
add_executable(test_netserver_gtest unit/test_netserver_gtest.cpp)
target_include_directories(test_netserver_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_netserver_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME netserver_gtest COMMAND test_netserver_gtest)

# test_mserv_gtest — master server wire format.  1x mserv.c / mserv.h.
add_executable(test_mserv_gtest unit/test_mserv_gtest.cpp)
target_include_directories(test_mserv_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_mserv_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME mserv_gtest COMMAND test_mserv_gtest)

# test_netchat_gtest — who sees a chat message.  1x hu_stuff.c:349.
add_executable(test_netchat_gtest unit/test_netchat_gtest.cpp)
target_include_directories(test_netchat_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_netchat_gtest PRIVATE
    util_base
    gtest
)
add_test(NAME netchat_gtest COMMAND test_netchat_gtest)

# test_netaddr_gtest — "host[:port]" addresses.
add_executable(test_netaddr_gtest unit/test_netaddr_gtest.cpp)
target_include_directories(test_netaddr_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_netaddr_gtest PRIVATE gtest)
if(WIN32)
  target_link_libraries(test_netaddr_gtest PRIVATE ws2_32)
endif()
add_test(NAME netaddr_gtest COMMAND test_netaddr_gtest)

# test_successor_gtest — which player takes over when the host leaves.
add_executable(test_successor_gtest unit/test_successor_gtest.cpp)
target_include_directories(test_successor_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_successor_gtest PRIVATE gtest gtest_main)
add_test(NAME successor_gtest COMMAND test_successor_gtest)

# test_splitlayout_gtest — where each player's view goes on a split screen.
add_executable(test_splitlayout_gtest unit/test_splitlayout_gtest.cpp)
target_include_directories(test_splitlayout_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_splitlayout_gtest PRIVATE gtest gtest_main)
add_test(NAME splitlayout_gtest COMMAND test_splitlayout_gtest)

# test_padcontrol_gtest — which controller drives which player, and what the sticks ask for.
add_executable(test_padcontrol_gtest unit/test_padcontrol_gtest.cpp)
target_include_directories(test_padcontrol_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_padcontrol_gtest PRIVATE gtest gtest_main)
add_test(NAME padcontrol_gtest COMMAND test_padcontrol_gtest)

# test_mouseinput_gtest - mouse buttons, the wheel, and fractional movement.
add_executable(test_mouseinput_gtest unit/test_mouseinput_gtest.cpp)
target_include_directories(test_mouseinput_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_mouseinput_gtest PRIVATE gtest gtest_main)
add_test(NAME mouseinput_gtest COMMAND test_mouseinput_gtest)

# test_sprite_geom_gtest - where OpenGL stands a sprite on its thing.
add_executable(test_sprite_geom_gtest unit/test_sprite_geom_gtest.cpp)
target_include_directories(test_sprite_geom_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_sprite_geom_gtest PRIVATE gtest gtest_main)
add_test(NAME sprite_geom_gtest COMMAND test_sprite_geom_gtest)

# test_sprite_halo_gtest - which flying sprites draw a corona.
add_executable(test_sprite_halo_gtest unit/test_sprite_halo_gtest.cpp)
target_include_directories(test_sprite_halo_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_sprite_halo_gtest PRIVATE gtest gtest_main)
add_test(NAME sprite_halo_gtest COMMAND test_sprite_halo_gtest)

# test_present_gtest - the software picture keeps its shape in any window.
add_executable(test_present_gtest unit/test_present_gtest.cpp)
target_include_directories(test_present_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_present_gtest PRIVATE gtest gtest_main ${SDL3_LIBRARIES})
add_test(NAME present_gtest COMMAND test_present_gtest)

# test_interp_gtest - drawing between two tics.
add_executable(test_interp_gtest unit/test_interp_gtest.cpp)
target_include_directories(test_interp_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_interp_gtest PRIVATE gtest gtest_main)
add_test(NAME interp_gtest COMMAND test_interp_gtest)

# test_silence_gtest — noticing on time that a server has gone quiet.
add_executable(test_silence_gtest unit/test_silence_gtest.cpp)
target_include_directories(test_silence_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_silence_gtest PRIVATE gtest gtest_main)
add_test(NAME silence_gtest COMMAND test_silence_gtest)

# test_padsetup_gtest — the panel a controller player sets name, colour and skin in.
add_executable(test_padsetup_gtest unit/test_padsetup_gtest.cpp)
target_include_directories(test_padsetup_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_padsetup_gtest PRIVATE gtest gtest_main)
add_test(NAME padsetup_gtest COMMAND test_padsetup_gtest)

# test_padbind_gtest - what each button of a controller does.
add_executable(test_padbind_gtest unit/test_padbind_gtest.cpp)
target_include_directories(test_padbind_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_padbind_gtest PRIVATE gtest gtest_main)
add_test(NAME padbind_gtest COMMAND test_padbind_gtest)

# test_touchpad_gtest - the controls on a touchscreen.
add_executable(test_touchpad_gtest unit/test_touchpad_gtest.cpp)
target_include_directories(test_touchpad_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_touchpad_gtest PRIVATE gtest gtest_main)
add_test(NAME touchpad_gtest COMMAND test_touchpad_gtest)

# test_padextras_gtest — button names, light colour, rumble and gyro of a controller.
add_executable(test_padextras_gtest unit/test_padextras_gtest.cpp)
target_include_directories(test_padextras_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(test_padextras_gtest PRIVATE gtest gtest_main)
add_test(NAME padextras_gtest COMMAND test_padextras_gtest)

# test_netprobe_gtest — asking whether a player can be reached, over loopback.
add_executable(test_netprobe_gtest unit/test_netprobe_gtest.cpp ../net/n_probe.cpp)
target_include_directories(test_netprobe_gtest PRIVATE ${CMAKE_SOURCE_DIR}/include ${ENET_INCLUDE_DIRS})
target_link_libraries(test_netprobe_gtest PRIVATE gtest gtest_main ${ENET_LIBRARIES})
if(WIN32)
  target_link_libraries(test_netprobe_gtest PRIVATE ws2_32 winmm)
endif()
add_test(NAME netprobe_gtest COMMAND test_netprobe_gtest)

# the fake master uses POSIX sockets (arpa/inet.h): not built on Windows
if(UNIX)
# test_mserv_client_gtest — master server client against a fake master on loopback.
add_executable(test_mserv_client_gtest unit/test_mserv_client_gtest.cpp ../net/n_mserv.cpp)
target_include_directories(test_mserv_client_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_mserv_client_gtest PRIVATE
    util_base
    gtest
    pthread
)
add_test(NAME mserv_client_gtest COMMAND test_mserv_client_gtest)
endif()

# ---------------------------------------------------------------------------
# test_enet_adapter_gtest — EnetNetworkAdapter with one server and two clients on
# loopback: targeted sends, client->server, stale peer indices.
# ---------------------------------------------------------------------------
add_executable(test_enet_adapter_gtest unit/test_enet_adapter_gtest.cpp ../net/EnetNetworkAdapter.cpp)
target_include_directories(test_enet_adapter_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_enet_adapter_gtest PRIVATE
    ${ENET_LIBRARIES}
    gtest
)
if(WIN32)
  target_link_libraries(test_enet_adapter_gtest PRIVATE ws2_32 winmm)
endif()
add_test(NAME enet_adapter_gtest COMMAND test_enet_adapter_gtest)

# ---------------------------------------------------------------------------
# test_vector — vec_t<fixed_t> operations.
# Links against util_base (no interface deps needed).
# ---------------------------------------------------------------------------
add_executable(test_vector unit/test_vector.cpp)
target_include_directories(test_vector PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_vector util_base)
target_compile_definitions(test_vector PRIVATE SDL_MAIN_HANDLED)
add_test(NAME vector COMMAND test_vector)

# ---------------------------------------------------------------------------
# test_console — console variable (CV_*) flag constants.
#
# test_console only needs CV_OnOff/YesNo/Unsigned at runtime; all other
# references (sizeof, enum flag values) are compile-time.  Those three arrays
# are defined in test_console_stubs.cpp so the test links against util_base
# only, avoiding the command.cpp → z_zone → m_misc → wad → dehacked
# dependency chain that would require ~200 engine stubs.
# ---------------------------------------------------------------------------
add_executable(test_console
    unit/test_console.cpp
    unit/test_console_stubs.cpp
)
target_include_directories(test_console PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_console util_base)
target_compile_definitions(test_console PRIVATE SDL_MAIN_HANDLED)
add_test(NAME console COMMAND test_console)

# ---------------------------------------------------------------------------
# test_video — video subsystem constant and type checks.
# ---------------------------------------------------------------------------
add_executable(test_video unit/test_video.cpp)
target_include_directories(test_video PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_video util)
target_compile_definitions(test_video PRIVATE SDL_MAIN_HANDLED)
add_test(NAME video COMMAND test_video)

# ---------------------------------------------------------------------------
# test_bot — bot AI flag and constant values.
# ---------------------------------------------------------------------------
add_executable(test_bot unit/test_bot.cpp)
target_include_directories(test_bot PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_bot util)
target_compile_definitions(test_bot PRIVATE SDL_MAIN_HANDLED)
add_test(NAME bot COMMAND test_bot)

# ---------------------------------------------------------------------------
# test_tnl_packets — TNL packet field structure checks.
# ---------------------------------------------------------------------------
add_executable(test_tnl_packets unit/test_tnl_packets.cpp)
target_include_directories(test_tnl_packets PRIVATE ${SDL3_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/tnl)
target_link_libraries(test_tnl_packets util)
target_compile_definitions(test_tnl_packets PRIVATE SDL_MAIN_HANDLED)
add_test(NAME tnl_packets COMMAND test_tnl_packets)

# ---------------------------------------------------------------------------
# test_mapinfo — MapInfo struct field and enum checks.
# ---------------------------------------------------------------------------
add_executable(test_mapinfo unit/test_mapinfo.cpp)
target_include_directories(test_mapinfo PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_mapinfo util)
target_compile_definitions(test_mapinfo PRIVATE SDL_MAIN_HANDLED)
add_test(NAME mapinfo COMMAND test_mapinfo)

# ---------------------------------------------------------------------------
# test_umapinfo — UMAPINFO storage (1x umapinfo.c) on top of the bundled parser.
# ---------------------------------------------------------------------------
add_executable(test_umapinfo unit/test_umapinfo.cpp ${CMAKE_SOURCE_DIR}/engine/g_umapinfo.cpp)
target_link_libraries(test_umapinfo umapinfo)
target_include_directories(test_umapinfo PRIVATE ${CMAKE_SOURCE_DIR}/thirdparty/umapinfo)
add_test(NAME umapinfo COMMAND test_umapinfo)

add_test(NAME umapinfo_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_umapinfo_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(umapinfo_smoke PROPERTIES SKIP_RETURN_CODE 77)

# MAPINFO in the style of ZDoom, as Chex Quest 3 has.
add_test(NAME zmapinfo
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_zmapinfo_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(zmapinfo PROPERTIES SKIP_RETURN_CODE 77)
# and its maps: exits, locks and compact scripts of ZDoom.
add_test(NAME zmap
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_zmap_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(zmap PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)
# and its new monsters, missiles and items (DECORATE).
add_test(NAME decorate
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_decorate_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(decorate PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)

# 1x command-line switches: -nomonsters and -deh.
# Every 1x cvar, command, option and FraggleScript name exists in 2x or is on the allow list.
if(Python3_Interpreter_FOUND)
    add_test(NAME inventory_names
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/inventory/inventory.py check ${CMAKE_SOURCE_DIR})
endif()

add_test(NAME switches_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_switches_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(switches_smoke PROPERTIES SKIP_RETURN_CODE 77)

# With sound off the sound list is still read: no "Sound ID n not found!" on the screen.
add_test(NAME nosound_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_nosound_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(nosound_smoke PROPERTIES SKIP_RETURN_CODE 77)

# A sound that has ended gives its channel back (OpenAL): many of them do not silence the game.
add_test(NAME sound_channels
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_sound_channels.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(sound_channels PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# Random sound sequences leave the game's random numbers alone.
add_test(NAME sndseq_random
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_sndseq_test.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(sndseq_random PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

# Server plus three clients over ENet on localhost. Skips (77) without DOOM1.WAD or the binary.
add_test(NAME enet_multiclient
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_multiclient.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(enet_multiclient PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)

add_test(NAME enet_worldsync_patrol
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} patrol)
set_tests_properties(enet_worldsync_patrol PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_combat
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} combat)
set_tests_properties(enet_worldsync_combat PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_join
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} join)
set_tests_properties(enet_worldsync_join PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_kick
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} kick)
set_tests_properties(enet_worldsync_kick PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_maps
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} maps)
set_tests_properties(enet_worldsync_maps PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_warp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} warp)
set_tests_properties(enet_worldsync_warp PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_vote
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} vote)
set_tests_properties(enet_worldsync_vote PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)

add_test(NAME enet_worldsync_long
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} long)
set_tests_properties(enet_worldsync_long PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

foreach(_s vote_late smooth repair_nudge repair_massacre dm sides flags posts assault bots split orders hosted_bots crowd
           migrate migrate_crash migrate_bots migrate_twice migrate_exit migrate_slow
           migrate_ping migrate_prefer migrate_unreachable migrate_unheard
           migrate_handover migrate_halfway)
  add_test(NAME enet_worldsync_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(enet_worldsync_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()

# Hosting and joining through the menus
foreach(_s lan address noanswer screen modern modern_noanswer)
  add_test(NAME menu_netplay_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_menu_netplay.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(menu_netplay_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()

# The modern menus: keyboard, mouse, controller, the switch to the classic ones.
foreach(_s keys mouse pad style small demo look episodes lobby hosting flags posts goals match frags minute buttons console video)
  add_test(NAME modern_menus_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_modern_menus.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(modern_menus_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()

# Capture the flag: taking, dropping, returning and scoring, and a saved game while a flag is away.
foreach(_s rules drop limit save bots own)
  add_test(NAME ctf_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_ctf.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(ctf_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endforeach()

# Domination: taking and holding posts, the end of a level, a saved game, and where posts are on any level.
foreach(_s rules limit exit save levels bots)
  add_test(NAME domination_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_domination.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(domination_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endforeach()

# Assault: the goals, the gate, both rounds and who wins, a saved game, and where the goals are on any level.
foreach(_s rules fight leash save bots arms drop regroup storeys levels dam)
  add_test(NAME assault_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_assault.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(assault_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endforeach()

# doors - those that open at the line, with a tag that is for something else and without one.
add_test(NAME doors
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_doors.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(doors PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# choose_game - several games on one computer, changing between them, saved games for each.
add_test(NAME choose_game
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_choose_game.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(choose_game PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# same_window - on Windows the window stays from one game to the next, for those who share it.
add_test(NAME same_window
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_same_window.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(same_window PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240 RUN_SERIAL TRUE)

# Game controllers on a split screen, with virtual ones.
foreach(_s join solo maps setup extras eight deck dock quit gyro)
  add_test(NAME pad_splitscreen_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_pad_test.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(pad_splitscreen_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)
endforeach()

# A controller zooms and moves the map while it is open.
foreach(_s single split)
  add_test(NAME pad_map_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_pad_map.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(pad_map_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)
endforeach()

# Pictures of the other games; each skipped without its IWAD in the build directory.
foreach(_c "floor chex" "ending chex" "door hexen" "bar heretic" "start chex3")
  separate_arguments(_c)
  list(GET _c 0 _s)
  list(GET _c 1 _g)
  add_test(NAME other_games_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_other_games.py
          ${CMAKE_BINARY_DIR}/${_g}.wad ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(other_games_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 240)
endforeach()

# A controller chooses and uses what the player carries; skipped without heretic.wad in the build directory.
add_test(NAME pad_items
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_pad_items.py
        ${CMAKE_BINARY_DIR}/heretic.wad ${CMAKE_BINARY_DIR})
set_tests_properties(pad_items PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# The same in Heretic; skipped without heretic.wad in the build directory.
foreach(_s combat join kick maps warp dm bots)
  add_test(NAME enet_worldsync_heretic_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
          ${CMAKE_BINARY_DIR}/heretic.wad ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(enet_worldsync_heretic_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()

# And in Hexen; skipped without hexen.wad.
foreach(_s combat join kick maps warp dm bots)
  add_test(NAME enet_worldsync_hexen_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
          ${CMAKE_BINARY_DIR}/hexen.wad ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(enet_worldsync_hexen_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()

# Hexen's three classes with all their weapons.
add_test(NAME enet_worldsync_hexen_classes
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/hexen.wad ${CMAKE_BINARY_DIR} classes)
set_tests_properties(enet_worldsync_hexen_classes PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# Hexen's hubs, and the host leaving in both games.
add_test(NAME enet_worldsync_hexen_hubs
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/hexen.wad ${CMAKE_BINARY_DIR} hubs)
set_tests_properties(enet_worldsync_hexen_hubs PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
foreach(_g heretic hexen)
  foreach(_s migrate migrate_crash migrate_twice migrate_exit)
    add_test(NAME enet_worldsync_${_g}_${_s}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
            ${CMAKE_BINARY_DIR}/${_g}.wad ${CMAKE_BINARY_DIR} ${_s})
    set_tests_properties(enet_worldsync_${_g}_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  endforeach()
endforeach()

# The same over a bad connection (parity/udp_proxy.py): delay ms, jitter ms, loss % each way.
foreach(_s combat join kick maps vote repair_massacre dm sides flags bots hosted_bots crowd
           migrate migrate_crash migrate_bots migrate_twice migrate_exit migrate_slow)
  add_test(NAME enet_netsim_${_s}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
          ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${_s})
  set_tests_properties(enet_netsim_${_s} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
      ENVIRONMENT "DL_NETSIM=150 80 10")
endforeach()

add_test(NAME wait_players_cmdline
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_wait_players.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(wait_players_cmdline PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

# The game is started away from its files.
add_test(NAME find_files
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_find_files.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(find_files PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)

add_test(NAME save_exact
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_save_exact.py
        ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(save_exact PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

# The same for Heretic, whose ambient sounds roll the game's random numbers.
add_test(NAME save_exact_heretic
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_save_exact.py
        ${CMAKE_BINARY_DIR}/heretic.wad ${CMAKE_BINARY_DIR})
set_tests_properties(save_exact_heretic PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

# And Hexen, with its scripts, leaves, lightning and random animations.
add_test(NAME save_exact_hexen
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_save_exact.py
        ${CMAKE_BINARY_DIR}/hexen.wad ${CMAKE_BINARY_DIR})
set_tests_properties(save_exact_hexen PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
    ENVIRONMENT "DL_MAPS=1 2 3")

# Saving, loading and joining while Hexen's polyobjs move.
add_test(NAME save_exact_hexen_polys
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_save_exact.py
        ${CMAKE_BINARY_DIR}/hexen.wad ${CMAKE_BINARY_DIR})
set_tests_properties(save_exact_hexen_polys PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
    ENVIRONMENT "DL_MAPS=1 2 5;DL_ARGS=-movepolys 60")
add_test(NAME enet_worldsync_hexen_polys
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_enet_worldsync.py
        ${CMAKE_BINARY_DIR}/hexen.wad ${CMAKE_BINARY_DIR} polys)
set_tests_properties(enet_worldsync_hexen_polys PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

add_test(NAME chex_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_chex_test.py
        ${CMAKE_BINARY_DIR}/chex.wad ${CMAKE_BINARY_DIR})
set_tests_properties(chex_smoke PROPERTIES SKIP_RETURN_CODE 77)

# ---------------------------------------------------------------------------
# test_qmus2mid — MUS to MIDI options midi_compress / midi_create_program,
# plus a strict SMF walk. A synthetic MUS is built in the test, so a WAD is optional.
# ---------------------------------------------------------------------------
add_executable(test_qmus2mid unit/test_qmus2mid.cpp ${CMAKE_SOURCE_DIR}/audio/qmus2mid.cpp)
target_include_directories(test_qmus2mid PRIVATE ${SDL3_INCLUDE_DIRS})
target_compile_definitions(test_qmus2mid PRIVATE SDL_MAIN_HANDLED)
add_test(NAME qmus2mid COMMAND test_qmus2mid ${CMAKE_BINARY_DIR}/DOOM1.WAD)
set_tests_properties(qmus2mid PROPERTIES SKIP_RETURN_CODE 77)

# MIDI through the soundfont the game ships (get_soundfont.sh fetches it)
add_executable(test_midi_soundfont unit/test_midi_soundfont.cpp)
target_include_directories(test_midi_soundfont PRIVATE ${SDL3_INCLUDE_DIRS} ${SDL3MIXER_INCLUDE_DIRS})
target_link_libraries(test_midi_soundfont PRIVATE ${SDL3MIXER_LIBRARIES} ${SDL3_LIBRARIES})
target_link_directories(test_midi_soundfont PRIVATE ${SDL3_LIBRARY_DIRS} ${SDL3MIXER_LIBRARY_DIRS})
target_compile_definitions(test_midi_soundfont PRIVATE SDL_MAIN_HANDLED)
add_test(NAME midi_soundfont COMMAND test_midi_soundfont ${CMAKE_BINARY_DIR}/TimGM6mb.sf2)
set_tests_properties(midi_soundfont PROPERTIES SKIP_RETURN_CODE 77)

# ---------------------------------------------------------------------------
# test_acs — ACS script VM type and operation checks.
# ---------------------------------------------------------------------------
add_executable(test_acs unit/test_acs.cpp)
target_include_directories(test_acs PRIVATE ${SDL3_INCLUDE_DIRS})
target_link_libraries(test_acs util)
target_compile_definitions(test_acs PRIVATE SDL_MAIN_HANDLED)
add_test(NAME acs COMMAND test_acs)

# ---------------------------------------------------------------------------
# test_wad_lump_gtest — Google Test version of WAD lump lookup tests.
# Demonstrates GTest/Mock infrastructure with MockWadRepository.
# ---------------------------------------------------------------------------
add_executable(test_wad_lump_gtest unit/test_wad_lump_gtest.cpp)
target_include_directories(test_wad_lump_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_wad_lump_gtest PRIVATE
    MockWad
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_wad_lump_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME wad_lump_gtest COMMAND test_wad_lump_gtest)

# ---------------------------------------------------------------------------
# test_wad_lump_reader — WadLumpReader component tests with MockWadRepository.
# Demonstrates full DI pattern: WadLumpReader -> IWadRepository -> MockWadRepository.
# ---------------------------------------------------------------------------
add_executable(test_wad_lump_reader unit/test_wad_lump_reader.cpp)
target_include_directories(test_wad_lump_reader PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/util
)
target_link_libraries(test_wad_lump_reader PRIVATE
    MockWad
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_wad_lump_reader PRIVATE SDL_MAIN_HANDLED)
add_test(NAME wad_lump_reader COMMAND test_wad_lump_reader)

# ---------------------------------------------------------------------------
# test_game_state_gtest — IGameStateProvider DI pattern demonstration.
# ---------------------------------------------------------------------------
add_executable(test_game_state_gtest unit/test_game_state_gtest.cpp)
target_include_directories(test_game_state_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_game_state_gtest PRIVATE
    MockGame
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_game_state_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME game_state_gtest COMMAND test_game_state_gtest)

# ---------------------------------------------------------------------------
# test_cvar_gtest — ICVarProvider DI pattern demonstration.
# ---------------------------------------------------------------------------
add_executable(test_cvar_gtest unit/test_cvar_gtest.cpp)
target_include_directories(test_cvar_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_cvar_gtest PRIVATE
    MockCVar
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_cvar_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME cvar_gtest COMMAND test_cvar_gtest)

# ---------------------------------------------------------------------------
# test_render_backend_gtest — IRenderBackend DI pattern demonstration.
# ---------------------------------------------------------------------------
add_executable(test_render_backend_gtest unit/test_render_backend_gtest.cpp)
target_include_directories(test_render_backend_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_render_backend_gtest PRIVATE
    MockRender
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_render_backend_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME render_backend_gtest COMMAND test_render_backend_gtest)

# ---------------------------------------------------------------------------
# test_sound_emitter_gtest — SoundEmitterComponent with MockSoundSystem.
# ---------------------------------------------------------------------------
add_executable(test_sound_emitter_gtest unit/test_sound_emitter_gtest.cpp)
target_include_directories(test_sound_emitter_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_sound_emitter_gtest PRIVATE
    MockSound
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_sound_emitter_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME sound_emitter_gtest COMMAND test_sound_emitter_gtest)

# ---------------------------------------------------------------------------
# test_hud_gtest — HUDComponent with MockGameStateProvider.
# ---------------------------------------------------------------------------
add_executable(test_hud_gtest unit/test_hud_gtest.cpp)
target_include_directories(test_hud_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_hud_gtest PRIVATE
    MockGame
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_hud_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME hud_gtest COMMAND test_hud_gtest)

# ---------------------------------------------------------------------------
# test_bsp_traverser_gtest — BSPTraverserComponent with MockRenderBackend.
# ---------------------------------------------------------------------------
add_executable(test_bsp_traverser_gtest unit/test_bsp_traverser_gtest.cpp)
target_include_directories(test_bsp_traverser_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_bsp_traverser_gtest PRIVATE
    MockRender
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_bsp_traverser_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME bsp_traverser_gtest COMMAND test_bsp_traverser_gtest)

# ---------------------------------------------------------------------------
# test_bsp_compiler_gtest — BspCompiler (ZDBSP library) tests.
# Tests that BspCompiler produces valid GL nodes from a minimal map.
# ---------------------------------------------------------------------------
add_executable(test_bsp_compiler_gtest unit/test_bsp_compiler_gtest.cpp)
target_include_directories(test_bsp_compiler_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/engine
    ${CMAKE_SOURCE_DIR}/thirdparty/zdbsp
    ${CMAKE_SOURCE_DIR}/thirdparty/zdbsp/zlib
)
# Link order: Use linker group to handle circular dependencies between zdbsp and zlib
# zdbsp uses zlib functions, so zlib must be resolvable after zdbsp is processed
target_link_libraries(test_bsp_compiler_gtest PRIVATE
    "-Wl,--start-group"
    doomengine
    gtest
    zdbsp
    ZLIB::ZLIB
    "-Wl,--end-group"
)
target_compile_definitions(test_bsp_compiler_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME bsp_compiler_gtest COMMAND test_bsp_compiler_gtest)

# ---------------------------------------------------------------------------
# test_graphics_settings_gtest — GraphicsSettingsComponent with MockCVarProvider.
# ---------------------------------------------------------------------------
add_executable(test_graphics_settings_gtest unit/test_graphics_settings_gtest.cpp)
target_include_directories(test_graphics_settings_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_graphics_settings_gtest PRIVATE
    MockCVar
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_graphics_settings_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME graphics_settings_gtest COMMAND test_graphics_settings_gtest)

# ---------------------------------------------------------------------------
# test_network_provider_gtest — INetworkProvider DI pattern demonstration.
# ---------------------------------------------------------------------------
add_executable(test_network_provider_gtest unit/test_network_provider_gtest.cpp)
target_include_directories(test_network_provider_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_network_provider_gtest PRIVATE
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_network_provider_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME network_provider_gtest COMMAND test_network_provider_gtest)

# ---------------------------------------------------------------------------
# test_input_provider_gtest — IInputProvider DI pattern demonstration.
# ---------------------------------------------------------------------------
add_executable(test_input_provider_gtest unit/test_input_provider_gtest.cpp)
target_include_directories(test_input_provider_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
    ${SDL3_INCLUDE_DIRS}
)
target_link_libraries(test_input_provider_gtest PRIVATE
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_input_provider_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME input_provider_gtest COMMAND test_input_provider_gtest)

# ---------------------------------------------------------------------------
# test_renderer_gtest — IRenderer DI pattern demonstration.
# ---------------------------------------------------------------------------
add_executable(test_renderer_gtest unit/test_renderer_gtest.cpp)
target_include_directories(test_renderer_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
    ${CMAKE_SOURCE_DIR}/include/game
)
target_link_libraries(test_renderer_gtest PRIVATE
    gtest
    gmock
    TestInterfaces
)
target_compile_definitions(test_renderer_gtest PRIVATE SDL_MAIN_HANDLED)
add_test(NAME renderer_gtest COMMAND test_renderer_gtest)

# test_restartlevel_gtest — when restartlevel is allowed.  1x d_netcmd.c:806.
add_executable(test_restartlevel_gtest unit/test_restartlevel_gtest.cpp)
target_include_directories(test_restartlevel_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_restartlevel_gtest PRIVATE gtest)
add_test(NAME restartlevel_gtest COMMAND test_restartlevel_gtest)

# test_exitlevel_gtest — when exitlevel is allowed.  1x d_netcmd.c:922.
add_executable(test_exitlevel_gtest unit/test_exitlevel_gtest.cpp)
target_include_directories(test_exitlevel_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_exitlevel_gtest PRIVATE gtest)
add_test(NAME exitlevel_gtest COMMAND test_exitlevel_gtest)

# test_doordelay_gtest — door/platform delay control.  1x p_fab.c:49-68.
add_executable(test_doordelay_gtest unit/test_doordelay_gtest.cpp)
target_include_directories(test_doordelay_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_doordelay_gtest PRIVATE gtest)
add_test(NAME doordelay_gtest COMMAND test_doordelay_gtest)

# test_tiredrun_gtest — tired run and drowning.  1x p_user.c:403, 1189, r_main.c:1356.
add_executable(test_tiredrun_gtest unit/test_tiredrun_gtest.cpp)
target_include_directories(test_tiredrun_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_tiredrun_gtest PRIVATE gtest)
add_test(NAME tiredrun_gtest COMMAND test_tiredrun_gtest)

# test_voodoo_gtest — voodoo doll modes and instadeath.  1x p_map.c:255, p_inter.c:2765.
add_executable(test_voodoo_gtest unit/test_voodoo_gtest.cpp)
target_include_directories(test_voodoo_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_voodoo_gtest PRIVATE gtest)
add_test(NAME voodoo_gtest COMMAND test_voodoo_gtest)

# test_fsweapon_gtest — FraggleScript weapon numbers (1x order).  1x d_items.h:217.
add_executable(test_fsweapon_gtest unit/test_fsweapon_gtest.cpp)
target_include_directories(test_fsweapon_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_fsweapon_gtest PRIVATE gtest)
add_test(NAME fsweapon_gtest COMMAND test_fsweapon_gtest)

# test_fsmove_gtest — FraggleScript playerproperty movement state.
add_executable(test_fsmove_gtest unit/test_fsmove_gtest.cpp)
target_include_directories(test_fsmove_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_fsmove_gtest PRIVATE gtest gtest_main)
add_test(NAME fsmove_gtest COMMAND test_fsmove_gtest)

# test_fsmobjtype_gtest — FraggleScript mobj type numbers (1x order).  1x info.h:3022.
add_executable(test_fsmobjtype_gtest unit/test_fsmobjtype_gtest.cpp)
target_include_directories(test_fsmobjtype_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_fsmobjtype_gtest PRIVATE gtest)
add_test(NAME fsmobjtype_gtest COMMAND test_fsmobjtype_gtest)

# test_monsterai_gtest — MBF chase direction rules.  1x p_enemy.c:1651-2018.
add_executable(test_monsterai_gtest unit/test_monsterai_gtest.cpp)
target_include_directories(test_monsterai_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_monsterai_gtest PRIVATE gtest)
add_test(NAME monsterai_gtest COMMAND test_monsterai_gtest)

# test_torque_gtest — MBF torque (objects hanging over a ledge).  1x p_map.c:2468-2550.
add_executable(test_torque_gtest unit/test_torque_gtest.cpp ${CMAKE_SOURCE_DIR}/util_base/tables.cpp)
target_include_directories(test_torque_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/core
)
target_link_libraries(test_torque_gtest PRIVATE gtest)
add_test(NAME torque_gtest COMMAND test_torque_gtest)

# test_nodepatrol_gtest — path node patrolling rules.  1x p_enemy.c:2967.
add_executable(test_nodepatrol_gtest unit/test_nodepatrol_gtest.cpp)
target_include_directories(test_nodepatrol_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_nodepatrol_gtest PRIVATE gtest)
add_test(NAME nodepatrol_gtest COMMAND test_nodepatrol_gtest)

# test_headless_gtest — headless state-dump format.
add_executable(test_headless_gtest unit/test_headless_gtest.cpp)
target_include_directories(test_headless_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_headless_gtest PRIVATE gtest)
add_test(NAME headless_gtest COMMAND test_headless_gtest)

# trace_window_gtest — the -tracedemo tic window stays cold outside its range.
add_executable(test_trace_window_gtest
    unit/test_trace_window_gtest.cpp
    ${CMAKE_SOURCE_DIR}/util/parity_trace_core.cpp)
target_include_directories(test_trace_window_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_trace_window_gtest PRIVATE gtest ${CMAKE_DL_LIBS})
add_test(NAME trace_window_gtest COMMAND test_trace_window_gtest)

# diff_trace_script — field-only dump summary, trace diff, and bisect maxtics cap.
if(Python3_Interpreter_FOUND)
    add_test(NAME diff_trace_script
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/test_diff_trace.py)
    add_test(NAME frame_compare_script
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/compare_frames.py selftest)
    add_test(NAME actor_diff_script
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/actor_diff.py selftest)
endif()

# trace_flag_cli — -tracedemo / DL_TRACEDDEMO are recorded before the IWAD check.
add_test(NAME trace_flag_cli
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/parity/run_trace_flag_test.py $<TARGET_FILE:doomlegacy>)
set_tests_properties(trace_flag_cli PROPERTIES TIMEOUT 60)

# test_lightrules_gtest — sector light timing rules.  1x p_lights.c.
add_executable(test_lightrules_gtest unit/test_lightrules_gtest.cpp)
target_include_directories(test_lightrules_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_lightrules_gtest PRIVATE gtest)
add_test(NAME lightrules_gtest COMMAND test_lightrules_gtest)

# test_monsterfriction_gtest — monster friction / momentum.  1x p_enemy.c:1262.
add_executable(test_monsterfriction_gtest unit/test_monsterfriction_gtest.cpp)
target_include_directories(test_monsterfriction_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_monsterfriction_gtest PRIVATE gtest)
add_test(NAME monsterfriction_gtest COMMAND test_monsterfriction_gtest)

# test_turbo_gtest — the turbo console command and allowturbo.  1x g_game.c:1473.
add_executable(test_turbo_gtest unit/test_turbo_gtest.cpp)
target_include_directories(test_turbo_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_turbo_gtest PRIVATE gtest)
add_test(NAME turbo_gtest COMMAND test_turbo_gtest)

# test_fragtable_gtest — the frag tables of frags/teamfrags.  1x hu_stuff.c:1184.
add_executable(test_fragtable_gtest unit/test_fragtable_gtest.cpp)
target_include_directories(test_fragtable_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_fragtable_gtest PRIVATE gtest)
add_test(NAME fragtable_gtest COMMAND test_fragtable_gtest)

# test_sides_gtest — who plays for blue and who for red.
add_executable(test_sides_gtest unit/test_sides_gtest.cpp)
target_include_directories(test_sides_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_sides_gtest PRIVATE gtest gtest_main)
add_test(NAME sides_gtest COMMAND test_sides_gtest)

# test_ctf_gtest — who takes a flag and who returns it.
add_executable(test_ctf_gtest unit/test_ctf_gtest.cpp)
target_include_directories(test_ctf_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_ctf_gtest PRIVATE gtest gtest_main)
add_test(NAME ctf_gtest COMMAND test_ctf_gtest)

# test_dom_gtest — how the posts of domination change hands.
add_executable(test_dom_gtest unit/test_dom_gtest.cpp)
target_include_directories(test_dom_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_dom_gtest PRIVATE gtest gtest_main)
add_test(NAME dom_gtest COMMAND test_dom_gtest)

# test_flow_gtest — how water finds its way around what stands in it.
add_executable(test_flow_gtest unit/test_flow_gtest.cpp ${CMAKE_SOURCE_DIR}/engine/p_waterflow.cpp)
target_include_directories(test_flow_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_flow_gtest PRIVATE gtest gtest_main)
add_test(NAME flow_gtest COMMAND test_flow_gtest)

# test_liquid_gtest — the pools of a level: which floors are one, how big, which way they run.
add_executable(test_liquid_gtest unit/test_liquid_gtest.cpp ${CMAKE_SOURCE_DIR}/engine/p_liquid.cpp)
target_include_directories(test_liquid_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_liquid_gtest PRIVATE gtest gtest_main)
add_test(NAME liquid_gtest COMMAND test_liquid_gtest)

# test_assault_gtest — how the goals of assault are taken, and who wins.
add_executable(test_assault_gtest unit/test_assault_gtest.cpp)
target_include_directories(test_assault_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_assault_gtest PRIVATE gtest gtest_main)
add_test(NAME assault_gtest COMMAND test_assault_gtest)

# test_playerinfo_gtest — the playerinfo line.  1x d_clisrv.c:3514.
add_executable(test_playerinfo_gtest unit/test_playerinfo_gtest.cpp)
target_include_directories(test_playerinfo_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_playerinfo_gtest PRIVATE gtest)
add_test(NAME playerinfo_gtest COMMAND test_playerinfo_gtest)

# test_fsconstants_gtest — FS_things.h flag numbers are bit positions of the engine's flag enums.
add_executable(test_fsconstants_gtest unit/test_fsconstants_gtest.cpp)
target_include_directories(test_fsconstants_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_compile_definitions(test_fsconstants_gtest PRIVATE FS_THINGS_PATH="${CMAKE_SOURCE_DIR}/resources/FS_things.h")
target_link_libraries(test_fsconstants_gtest PRIVATE gtest gtest_main)
add_test(NAME fsconstants_gtest COMMAND test_fsconstants_gtest)

# fsflags_system — objflag2/objeflag/lineflag in a real map (needs DOOM1.WAD in the build dir; skipped otherwise).
add_test(NAME fsflags_system
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_fsflags_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(fsflags_system PROPERTIES SKIP_RETURN_CODE 77)

# splitscreen_views — 2 to 8 local players each get a drawn view (software renderer).
add_test(NAME splitscreen_views
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_splitscreen.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(splitscreen_views PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

# split_bar - nothing is left over beside the small status bars (software).
add_test(NAME split_bar
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_split_bar.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(split_bar PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# steam_keyboard - a text box brings up Steam's keyboard on a Steam Deck.
add_test(NAME steam_keyboard
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_steam_keyboard.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(steam_keyboard PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# game_picker - several games and no -iwad: the player chooses, and is remembered.
add_test(NAME game_picker
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_game_picker.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(game_picker PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

# menu_pointer - the menu by finger, mouse and stick, and the dark picture behind it.
add_test(NAME menu_pointer
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_menu_pointer.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(menu_pointer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400)

# crosshair_views - drawn when switched on, and never over a demo.
add_test(NAME crosshair_views
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_crosshair.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(crosshair_views PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# deck_opengl - a Steam Deck starts with OpenGL, if it works.
add_test(NAME deck_opengl
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_deck_opengl.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(deck_opengl PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# interp_views - frames between tics differ from both, and leave the game alone.
add_test(NAME interp_views
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_interp.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(interp_views PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)

# gl_puff_walls - a puff in front of a wall leaves no hole in it (OpenGL, off screen).
add_test(NAME gl_puff_walls
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_gl_puff_walls.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(gl_puff_walls PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# water - under water there is fog and the floor is seen, from above something is mirrored.
add_test(NAME water
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_water.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${CMAKE_SOURCE_DIR}/resources)
set_tests_properties(water PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# liquids - acid moves, and is the old picture when that is off or a WAD has its own (off screen).
add_test(NAME liquids
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_liquids.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(liquids PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# swamp - algae break up where the player wades (off screen, shareware Heretic).
add_test(NAME swamp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_swamp.py ${CMAKE_BINARY_DIR})
set_tests_properties(swamp PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# gl_sky - the sky looks the same in both renderers (off screen).
add_test(NAME gl_sky
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_gl_sky.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(gl_sky PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# slopes - the floors that lean in the maps of ZDoom: walked on, and drawn.
add_test(NAME slopes
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_slope_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(slopes PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)

# gl_smoke_railing - a railing is seen through a spectre in front of it (OpenGL, off screen).
add_test(NAME gl_smoke_railing
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_gl_smoke_railing.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(gl_smoke_railing PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# gl_weapon_height - the weapon is as high above the status bar in OpenGL as in software.
add_test(NAME gl_weapon_height
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_gl_weapon_height.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(gl_weapon_height PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# gl_effects - bloom, ambient occlusion, fog, sunbeams, reflections and so on keep the picture right.
add_test(NAME gl_effects
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_gl_effects.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(gl_effects PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

# top_text - only what players are told is at the top of the screen, not what the game logs.
add_test(NAME top_text
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_top_text.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(top_text PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)

# bigscreen_software - up to 4K, with the status bar enlarged to match.
add_test(NAME bigscreen_software
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_bigscreen.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(bigscreen_software PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)

# fsfuncs_system — playerarmor/playeraddfrag/skincolor in a real map (1x t_func.c), same skip rule.
add_test(NAME fsfuncs_system
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_fsfuncs_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(fsfuncs_system PROPERTIES SKIP_RETURN_CODE 77)

# parity_patrol / parity_combat — 1x vs 2x state dumps must agree (see tests/parity/README.md).
# 1x is the recording in tests/parity/recorded (or DL_1X_DIR). Skipped without the shareware DOOM1.WAD.
add_test(NAME parity_patrol
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py patrol 1500 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
add_test(NAME parity_combat
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py combat 1200 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
# Stock DEMO1 replayed in both engines (vanilla demo format, 1x EN_demotic_109 path).
# 5025 dumps: the shareware lump is 5026 command tics; 1.x writes one extra idle tic.
add_test(NAME parity_demo1
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 1 5025)
set_tests_properties(parity_demo1 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
# DEMO2 matches 1x for 3835 dumps (the shareware lump is 3836 command tics;
# 2.x leaves the level one dump before 1.x, with no state difference before that).
add_test(NAME parity_demo2
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 2 3835)
set_tests_properties(parity_demo2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
add_test(NAME parity_demo3
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 3 2133)
set_tests_properties(parity_demo3 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
# Registered doom.wad DEMO1-3, and doom2.wad DEMO1 and DEMO2, match 1.48.18
# through the last gameplay tic. 1.x writes one extra idle tic, same as the shareware
# lumps. doom.wad DEMO3 is 3863 command tics; 3862 dumps cover the lump through the
# last shared tic. doom2.wad DEMO2 dies and reloads; 2000 dumps cover both lives.
# Skip 77 when the IWAD is not in the build directory. doom2.wad DEMO3 still diverges
# on the second life.
add_test(NAME parity_doom_demo1
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/doom.wad ${CMAKE_BINARY_DIR} 1 1709)
set_tests_properties(parity_doom_demo1 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
add_test(NAME parity_doom_demo2
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/doom.wad ${CMAKE_BINARY_DIR} 2 2346)
set_tests_properties(parity_doom_demo2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
add_test(NAME parity_doom_demo3
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/doom.wad ${CMAKE_BINARY_DIR} 3 3862)
set_tests_properties(parity_doom_demo3 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
add_test(NAME parity_doom2_demo1
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/doom2.wad ${CMAKE_BINARY_DIR} 1 1204)
set_tests_properties(parity_doom2_demo1 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
add_test(NAME parity_doom2_demo2
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/doom2.wad ${CMAKE_BINARY_DIR} 2 2000)
set_tests_properties(parity_doom2_demo2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
# First life matches. Second life is a 1.48.18 reload bug (extra voodoo dolls); the
# comparer reports that segment as a known skip. See src/docs/REMAINING_GAPS.md.
add_test(NAME parity_doom2_demo3
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_demo_test.py ${CMAKE_BINARY_DIR}/doom2.wad ${CMAKE_BINARY_DIR} 3 4470)
set_tests_properties(parity_doom2_demo3 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
# -addbottic must add a bot. Needs the IWAD, not the 1.48.18 binary.
add_test(NAME addbottic_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_addbottic_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(addbottic_smoke PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
# Monster listed before the player start: version 109 demo, single player and coop.
add_test(NAME parity_doom_order_sp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_doom_case_test.py order-sp ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_doom_order_sp PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 80)
add_test(NAME parity_doom_order_coop
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_doom_case_test.py order-coop ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_doom_order_coop PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 80)
# Deathmatch demo: player starts on a deathmatch spot, then thinker order and spawn RNG.
add_test(NAME parity_doom_order_dm
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_doom_case_test.py order-dm ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_doom_order_dm PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 80)
# Version 148 demo, monster listed before the player start. Tic 9 used to diverge (RNG 8 vs 7).
add_test(NAME parity_doom_order_148
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_doom_case_test.py order-148 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_doom_order_148 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 80)
# Version 109 crusher blood uses the gameplay RNG. Compared through tic 150, past the
# rising stroke where 1.48.18 pauses crushing and the next downward hits.
add_test(NAME parity_doom_crusher
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_doom_case_test.py crush ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_doom_crusher PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 80)
# The title demos of Freedoom and Doom against chocolate-doom (parity/recorded): same RNG index and players every
# tic to the end. Skipped (77) without get_test_data.sh.
foreach(demo freedoom-1 freedoom-2 freedoom-3 freedoom-4 doom1-1 doom1-2 doom1-3)
    string(REPLACE "-" ";" parts ${demo})
    list(GET parts 0 game)
    list(GET parts 1 k)
    add_test(NAME vanilla_${game}_demo${k}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_vanilla_demo_test.py ${game} ${CMAKE_BINARY_DIR} ${k})
    set_tests_properties(vanilla_${game}_demo${k} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()
# Heretic and Hexen demos against chocolate-doom (chocolate_raven_dump.patch): same RNG index and player
# state every tic. Heretic compares the demos of the shareware version with recordings (parity/recorded); Hexen
# skips (77) without DL_HEXEN_WAD and DL_RAVEN_REF.
foreach(game heretic hexen)
    foreach(k 1 2 3)
        add_test(NAME parity_${game}_demo${k}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_demo_test.py ${game} ${CMAKE_BINARY_DIR} ${k})
        set_tests_properties(parity_${game}_demo${k} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    endforeach()
endforeach()
# Random-input Heretic demos against chocolate-heretic, one per map and seed (maps and play the demos never reach).
# Episode 1 compares with recordings made with the shareware Heretic (parity/recorded), here and in the runs below.
# The others skip with 77 without DL_HERETIC_WAD and DL_CHOCOLATE_HERETIC (built with chocolate_raven_dump.patch).
foreach(spec 1_1_1 1_2_1 1_3_2 1_4_1 1_5_2 1_6_2 1_8_1 1_9_1 2_1_1 2_3_1 2_3_2 2_5_1 2_6_2 2_7_1 2_8_1 3_1_1 3_4_1 3_5_2 3_2_2 3_3_2 3_7_1 3_8_1 3_8_2 3_9_2 1_7_1 1_7_2 2_4_1 2_4_2 2_9_1 2_9_2 1_7_4 2_2_4 2_4_4 2_8_4 2_5_4 3_3_3 3_9_4 2_3_3 2_2_1 2_7_6 1_3_5 1_7_6 1_8_8 4_9_8 4_3_8 4_3_7 4_4_7 4_2_8 4_8_7 5_6_8 5_6_7 3_3_7 1_9_8 2_3_8 2_9_10 2_9_11 5_2_13 5_8_13 5_1_16 4_6_16 4_3_15 2_7_17)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 ep)
    list(GET spec_l 1 mp)
    list(GET spec_l 2 sd)
    add_test(NAME parity_heretic_synth_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd})
    set_tests_properties(parity_heretic_synth_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# Random-input Hexen demos against chocolate-hexen, one per map and seed (map_seed). Skips with 77 without DL_HEXEN_WAD
# and DL_CHOCOLATE_HEXEN (a chocolate-hexen built with chocolate_raven_dump.patch). Only maps that are in sync are listed;
# the rest are in docs/REMAINING_GAPS.md.
foreach(spec 3_4 8_9 2_3 1_1 1_2 6_7 5_6 9_10 10_11 13_14 11_12 12_13 7_8)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 mp)
    list(GET spec_l 1 sd)
    add_test(NAME parity_hexen_synth_m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_hexen_synth_test.py ${CMAKE_BINARY_DIR} ${mp} ${sd})
    set_tests_properties(parity_hexen_synth_m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# The same maps with the cleric (class 1) and mage (class 2): map_seed_class
foreach(cls 1 2)
    foreach(spec 3_4 8_9 2_3 1_1 1_2 6_7 5_6 9_10 10_11 13_14 11_12 12_13 7_8)
        string(REPLACE "_" ";" spec_l ${spec})
        list(GET spec_l 0 mp)
        list(GET spec_l 1 sd)
        add_test(NAME parity_hexen_synth_c${cls}_m${mp}s${sd}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_hexen_synth_test.py ${CMAKE_BINARY_DIR} ${mp} ${sd} 1500 3 ${cls})
        set_tests_properties(parity_hexen_synth_c${cls}_m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    endforeach()
endforeach()
# The fourth weapons: the pieces lie on player 1's start. Single player and two-player co-op.
foreach(np 1 2)
    foreach(cls 0 1 2)
        foreach(spec 3_4 8_9 2_3 1_1 1_2 6_7 5_6 9_10 10_11 13_14 11_12 12_13 4_5)
            string(REPLACE "_" ";" spec_l ${spec})
            list(GET spec_l 0 mp)
            list(GET spec_l 1 sd)
            add_test(NAME parity_hexen_pieces_c${cls}_p${np}_m${mp}s${sd}
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_hexen_synth_test.py ${CMAKE_BINARY_DIR} ${mp} ${sd} 1500 3 ${cls} ${np} pieces)
            set_tests_properties(parity_hexen_pieces_c${cls}_p${np}_m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
        endforeach()
    endforeach()
endforeach()
# Cooperative play with 2 to 4 players, the runs that are in sync: map_seed_players
foreach(spec 3_4_2 2_3_2 1_1_2 1_2_2 9_10_2 10_11_2 11_12_2 12_13_2 4_5_2 1_1_3 1_2_3 10_11_3 11_12_3 4_5_3 3_4_4 1_1_4 1_2_4 5_6_4 9_10_4 10_11_4 11_12_4 12_13_4 4_5_4 8_9_2 8_9_3 8_9_4 6_7_3 6_7_2 2_3_3 2_3_4 6_7_4 13_14_2 9_10_3 5_6_2 5_6_3 3_4_3 12_13_3 13_14_3 13_14_4)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 mp)
    list(GET spec_l 1 sd)
    list(GET spec_l 2 np)
    add_test(NAME parity_hexen_synth_coop${np}_m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_hexen_synth_test.py ${CMAKE_BINARY_DIR} ${mp} ${sd} 1500 3 0 ${np})
    set_tests_properties(parity_hexen_synth_coop${np}_m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()

# The nightmare skill (fast monster missiles and chase, no thinking-time wait): ep_map_seed
foreach(spec 1_4_19 1_4_20 3_3_19 5_1_19 5_6_19)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 ep)
    list(GET spec_l 1 mp)
    list(GET spec_l 2 sd)
    add_test(NAME parity_heretic_synth_nightmare_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd} 1500 4)
    set_tests_properties(parity_heretic_synth_nightmare_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# The baby skill: ep_map_seed
foreach(spec 3_9_21 5_6_22)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 ep)
    list(GET spec_l 1 mp)
    list(GET spec_l 2 sd)
    add_test(NAME parity_heretic_synth_baby_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd} 1500 0)
    set_tests_properties(parity_heretic_synth_baby_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# Long runs (4000 tics, hard): ep_map_seed. e3m5s27 needs the Minotaur fire owner, the raw momx = 1 and the
# Heretic radius block range.
foreach(spec 3_5_27 5_8_27 3_3_29 5_6_28 3_5_31 4_3_34 5_8_35)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 ep)
    list(GET spec_l 1 mp)
    list(GET spec_l 2 sd)
    add_test(NAME parity_heretic_synth_long_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd} 4000 3)
    set_tests_properties(parity_heretic_synth_long_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# Cooperative netgames played as a demo with 2 to 4 players: players_ep_map_seed. The chocolate-heretic reference
# plays the same demo (a netgame: monsters look for the other players again, no telefrag on spawn, friendly fire).
foreach(spec 2_1_1_21 3_2_8_21 4_5_6_21 3_3_5_21 2_5_6_22 3_4_2_22 4_1_4_22 3_2_3_21 4_5_6_64)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 np)
    list(GET spec_l 1 ep)
    list(GET spec_l 2 mp)
    list(GET spec_l 3 sd)
    add_test(NAME parity_heretic_synth_coop${np}_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd} 1500 3 ${np})
    set_tests_properties(parity_heretic_synth_coop${np}_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# Deathmatch (-deathmatch on both engines): spawn spots and fog, respawn, friendly fire, weapon pickups
foreach(spec 2_1_1_5 3_1_1_6 2_2_7_31 3_5_3_43 4_3_4_14 4_2_7_31 2_1_3_12 3_1_3_12 3_3_3_35 4_2_6_30 4_5_2_42 2_2_4_29 3_3_6_37 2_3_6_37 4_3_6_37 2_1_2_21 3_1_2_21 4_1_2_21 2_1_9_27 3_1_8_26 3_3_1_33 4_3_1_33 4_5_1_41)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 np)
    list(GET spec_l 1 ep)
    list(GET spec_l 2 mp)
    list(GET spec_l 3 sd)
    add_test(NAME parity_heretic_synth_dm${np}_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd} 1500 3 ${np} 1)
    set_tests_properties(parity_heretic_synth_dm${np}_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# Long deathmatch runs (3000 tics): respawns probe G_CheckSpot with the old mobj (a bloody skull or a crushed corpse),
# and weapon pickups switch weapons by vanilla's weapon values
foreach(spec 3_3_2_34 4_4_3_40)
    string(REPLACE "_" ";" spec_l ${spec})
    list(GET spec_l 0 np)
    list(GET spec_l 1 ep)
    list(GET spec_l 2 mp)
    list(GET spec_l 3 sd)
    add_test(NAME parity_heretic_synth_dmlong${np}_e${ep}m${mp}s${sd}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_raven_synth_test.py ${CMAKE_BINARY_DIR} ${ep} ${mp} ${sd} 3000 3 ${np} 1)
    set_tests_properties(parity_heretic_synth_dmlong${np}_e${ep}m${mp}s${sd} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
endforeach()
# Software-frame image comparison against 1.48.18 (task 115). Same skip rule as parity_demo*.
foreach(scene e1m1_open demo1_e1m5 colortst e1m1_corona e1m1_skygen)
    add_test(NAME parity_frame_${scene}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_frame_test.py ${scene}
                ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR}
                ${CMAKE_SOURCE_DIR}/../common/wads)
    set_tests_properties(parity_frame_${scene} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endforeach()
# Software present path: a width SDL pads (1366) must not shear the picture.
add_test(NAME frame_present_pitch
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_present_pitch.py
            ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(frame_present_pitch PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)
# OpenGL frames, same scenes. Skips (77) without the shareware DOOM1.WAD or OpenGL.
foreach(scene e1m1_open demo1_e1m5 colortst e1m1_corona e1m1_skygen)
    add_test(NAME parity_gl_frame_${scene}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_frame_test.py ${scene}
                ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR}
                ${CMAKE_SOURCE_DIR}/../common/wads gl)
    set_tests_properties(parity_gl_frame_${scene} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)
endforeach()
# MBF compat scenario (all five monsters, then the subsets that keep the pair interactions apart)
add_test(NAME parity_mbf_all
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py mbf 1000 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
add_test(NAME parity_mbf_enemies
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py mbf 300 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
add_test(NAME parity_mbf_friends
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py mbf 300 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
# 1,2,3 and 1,2,4: the player slides along a wall, a corpse is pushed past a living monster
add_test(NAME parity_mbf_slide
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py mbf 700 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_mbf_slide PROPERTIES ENVIRONMENT "MBF_ONLY=1,2,3")
add_test(NAME parity_mbf_corpse
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_parity_test.py mbf 700 ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(parity_mbf_corpse PROPERTIES ENVIRONMENT "MBF_ONLY=1,2,4")
set_tests_properties(parity_mbf_enemies PROPERTIES ENVIRONMENT "MBF_ONLY=2,3")
set_tests_properties(parity_mbf_friends PROPERTIES ENVIRONMENT "MBF_ONLY=4,5")

# parity_botnodes_* — the bot node graph (positions, links, costs) of stock maps must agree with 1x.
# Same requirements as the parity tests above. E1M1 has no teleporter, E1M3 and E1M8 have doors and lifts.
foreach(m 1 3 8)
    add_test(NAME parity_botnodes_e1m${m}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botnodes_test.py 1 ${m} ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
    set_tests_properties(parity_botnodes_e1m${m} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()

# hostage_smoke — hostage map variation (#90): headless E1M1 with add_hostage, every hostage_action.
add_test(NAME hostage_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_hostage_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
set_tests_properties(hostage_smoke PROPERTIES SKIP_RETURN_CODE 77)

# extnodes_smoke — XNOD, ZNOD, XGLN and ZGLN versions of E1M1 (built with the bundled ZDBSP) play like the stock map.
add_test(NAME extnodes_smoke
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_extnodes_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} ${CMAKE_SOURCE_DIR})
set_tests_properties(extnodes_smoke PROPERTIES SKIP_RETURN_CODE 77)

# parity_botpath_* — BotNodes::FindPath must return the same node list as 1x B_FindNextNode for the
# same start/destination pairs (a seeded set per map, one repeated, one start == destination).
foreach(m 1 3 8)
    add_test(NAME parity_botpath_e1m${m}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botpath_test.py 1 ${m} ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR})
    set_tests_properties(parity_botpath_e1m${m} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()
# parity_botcmd — the ticcmd stream of a bot (B_BuildTiccmd) in an E1M1 pickup scenario must match 1x.
add_test(NAME parity_botcmd
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botcmd_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 300)
set_tests_properties(parity_botcmd PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)
# parity_botcmd_combat — the same with a zombieman, shotgun guy and imp on the bot's way (aim, weapon change,
# drops, item pickup by another player). All 693 tics agree with 2x run with -stalecost (1x fails a repeated
# path search on its stale total_cost, the game does not reproduce that, see README.md).
add_test(NAME parity_botcmd_combat
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botcmd_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 690)
set_tests_properties(parity_botcmd_combat PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
    ENVIRONMENT "BOT_SCENARIO=combat;DL_TRIES=3")
# parity_botcmd_missile — two imps, a demon, a cacodemon and a barrel: missile avoidance, weapon change, death
# (a dead bot keeps its yaw in the ticcmd). The first 215 tics agree with trunk r1790; then the bot is
# 0.01 units off after a slide (see README.md).
add_test(NAME parity_botcmd_missile
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botcmd_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 215)
set_tests_properties(parity_botcmd_missile PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
    ENVIRONMENT "BOT_SCENARIO=missile;DL_TRIES=3")
# parity_botcmd_weapons — an arsenal and ammo next to the bot and a baron, a lost soul, an arachnotron and a
# cacodemon: weapon choice, missile and skull damage, a corpse lying under a monster, and the respawn
# (1x resets the bot's memory when it spawns). The first 655 tics agree with trunk r1790.
add_test(NAME parity_botcmd_weapons
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botcmd_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 655)
set_tests_properties(parity_botcmd_weapons PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
    ENVIRONMENT "BOT_SCENARIO=weapons;DL_TRIES=3")
# parity_botcmd_doors — no pickups at all: the bot looks for special lines, opens a door (use), walks through the
# nukage room (sector damage) and keeps going. Checked up to tic 376: at tic 349 1x commands a forward speed
# beyond what 2x's char ticcmd can hold (see README.md).
add_test(NAME parity_botcmd_doors
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/parity/run_botcmd_test.py ${CMAKE_BINARY_DIR}/DOOM1.WAD ${CMAKE_BINARY_DIR} 376)
set_tests_properties(parity_botcmd_doors PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 400
    ENVIRONMENT "BOT_SCENARIO=doors;DL_TRIES=3")
set_tests_properties(parity_patrol parity_combat parity_mbf_all parity_mbf_enemies parity_mbf_friends parity_mbf_slide parity_mbf_corpse PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 200)

# test_bossdeath_gtest — A_BossDeath rules.  1x p_enemy.c:5992-6267.
add_executable(test_bossdeath_gtest unit/test_bossdeath_gtest.cpp)
target_include_directories(test_bossdeath_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_bossdeath_gtest PRIVATE gtest)
add_test(NAME bossdeath_gtest COMMAND test_bossdeath_gtest)

# test_friction_gtest — which sectors and 3D floors give a thing its floor friction.  1x p_map.c:316-400.
add_executable(test_friction_gtest unit/test_friction_gtest.cpp)
target_include_directories(test_friction_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_friction_gtest PRIVATE gtest)
add_test(NAME friction_gtest COMMAND test_friction_gtest)

# test_translucency_gtest — translucent state ranges.  1x p_fab.c:230-300.
add_executable(test_translucency_gtest unit/test_translucency_gtest.cpp)
target_include_directories(test_translucency_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_translucency_gtest PRIVATE gtest)
add_test(NAME translucency_gtest COMMAND test_translucency_gtest)

# test_monsterinfight_gtest — monsterbehavior / Boom infight settings.  1x p_enemy.c:205-232, 521-596.
add_executable(test_monsterinfight_gtest unit/test_monsterinfight_gtest.cpp)
target_include_directories(test_monsterinfight_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_monsterinfight_gtest PRIVATE gtest)
add_test(NAME monsterinfight_gtest COMMAND test_monsterinfight_gtest)

# test_dehthing_gtest — DeHackEd thing number translation.  1x dehacked.c:1160-1262.
add_executable(test_dehthing_gtest unit/test_dehthing_gtest.cpp)
target_include_directories(test_dehthing_gtest PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
target_link_libraries(test_dehthing_gtest PRIVATE gtest)
add_test(NAME dehthing_gtest COMMAND test_dehthing_gtest)

# ---------------------------------------------------------------------------
# phobia_regression — issue #35. Runs the engine headless on DOOM2.WAD +
# phobiata.wad and checks the intro script behaves (DEHACKED lump loaded from
# the right file). Needs the WADs, so it is skipped unless these are set:
#   DOOMLEGACY_IWAD=/path/DOOM2.WAD  DOOMLEGACY_PHOBIA=/path/phobiata.wad
# ---------------------------------------------------------------------------
if(UNIX)
    add_test(NAME phobia_regression
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/integration/phobia_regression.py
                     $<TARGET_FILE:doomlegacy>)
    set_tests_properties(phobia_regression PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    add_test(NAME gl_vs_soft_parity
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/integration/gl_vs_soft_parity.py
                     $<TARGET_FILE:doomlegacy>)
    set_tests_properties(gl_vs_soft_parity PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
endif()


# "ctest -j" is safe: each test that opens a socket has its own ports.  The tests over a bad
# connection (label "netsim", left out by "ctest -LE netsim") count as two processors, so that
# the machine is not crowded out of their timing.
get_property(_all DIRECTORY PROPERTY TESTS)
set(_port 30000)
foreach(_t ${_all})
  if(_t MATCHES "^(enet_(worldsync|netsim)_|menu_netplay_|enet_multiclient$|wait_players_cmdline$)")
    set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "DL_TEST_PORT=${_port}")
    if(_t MATCHES "^enet_netsim_")
      set_property(TEST ${_t} PROPERTY PROCESSORS 2)
      set_property(TEST ${_t} APPEND PROPERTY LABELS netsim)
    endif()
    math(EXPR _port "${_port} + 20")
  endif()
  # xvfb-run -a can hand two tests the same display
  if(_t MATCHES "frame|^menu_netplay_screen$")
    set_property(TEST ${_t} APPEND PROPERTY RESOURCE_LOCK xvfb)
  endif()
endforeach()

# Netgames are played in real time and are most of the run.  A pull request runs one of each main
# kind; the rest are labelled "nightly" and left out with "ctest -LE nightly".
set(_pr_netgames enet_worldsync_combat enet_worldsync_join enet_worldsync_maps
    enet_worldsync_migrate enet_multiclient menu_netplay_lan menu_netplay_modern)
foreach(_t ${_all})
  if(_t MATCHES "^(enet_|menu_netplay_|wait_players)")
    list(FIND _pr_netgames ${_t} _i)
    if(_i EQUAL -1)
      set_property(TEST ${_t} APPEND PROPERTY LABELS nightly)
    endif()
  endif()
endforeach()

# Some netgames over a bad connection depend on who arrives when, which a busy machine upsets: the
# third player of "maps" must arrive between two levels, and in the migrations the next host must be
# in the game before the old one leaves.  Each failed now and then under "ctest -j4", never alone.
# dm and repair_massacre are long games that ran into their time limits beside other tests.
foreach(_s dm repair_massacre maps migrate migrate_crash migrate_bots migrate_twice migrate_exit migrate_slow)
  if(TEST enet_netsim_${_s})
    set_tests_properties(enet_netsim_${_s} PROPERTIES RUN_SERIAL TRUE)
  endif()
endforeach()

# More time for a build that runs slower, such as one with sanitizers.
set(TEST_TIME_FACTOR 1 CACHE STRING "Multiplies the time limits of the tests (a whole number)")
if(NOT TEST_TIME_FACTOR EQUAL 1)
  foreach(_t ${_all})
    set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "DL_TEST_SLOW=${TEST_TIME_FACTOR}")
    get_test_property(${_t} TIMEOUT _limit)
    if(_limit)
      math(EXPR _limit "${_limit} * ${TEST_TIME_FACTOR}")
      set_property(TEST ${_t} PROPERTY TIMEOUT ${_limit})
    endif()
  endforeach()
  # it counts late pictures, which a busy machine makes late by itself
  if(TEST enet_worldsync_smooth)
    set_tests_properties(enet_worldsync_smooth PROPERTIES RUN_SERIAL TRUE)
  endif()
endif()
