# Gnu Make makefile for Doom Legacy
# Copyright (C) 2002-2014 by Doom Legacy Team.
#
# $Id: Makefile 1109 2014-05-17 17:38:05Z smite-meister $
#
# This primary Makefile calls auxiliary Makefiles in subdirectories.
# Use 'make OPT=1' to make optimized version, else you'll get debug info.

# Platform autodetect.

UNAME = $(shell uname)

ifeq ($(UNAME),Linux)
export LINUX=1
else
export WIN=1
endif

# Debugging and optimization
ifdef OPT
CF = -O
else
CF = -g -O0
endif

# Dynamic or static linkage? I like static.
ifdef DYNAMIC
linkage = -DDYNAMIC_LINKAGE
else
linkage = 
endif

# Freeform defines
ifdef DEF
CF += -D$(DEF)
endif


# ----------- platform specific part begins
ifdef LINUX

# file removal utility
 RM = rm
# compiler
 platform  = -DLINUX
 interface = -DSDL -DSDL2 $(shell pkg-config --cflags sdl2 SDL2_mixer freetype2)
# linker. TNL is the in-tree stub (TNL_STUB_BUILD), same as the CMake build.
 LIBS	= $(shell pkg-config --libs sdl2 SDL2_mixer freetype2 libenet) -lpng -ljpeg -lz -ldl -lopenal
 OPENGLLIBS = -lGL -lGLU -lGLEW
 LDFLAGS = -Wall
# executable
 exename = doomlegacy2

else # assume WIN32 is defined

# file removal utility
 RM = rm
# compiler
 platform  = -D__WIN32__
 interface = -DSDL -DNO_MIXER $(shell sdl-config --cflags)
 CF += -mwindows
# linker
 LIBS	= -lmingw32 $(shell sdl-config --libs) SDL_mixer.lib -lpng -jpeg -lz -L. -ltnl -ltomcrypt -lwsock32
 OPENGLLIBS = -lopengl32 -lglu32
 LDFLAGS = -Wall -mwindows
# executable
 exename = doomlegacy2.exe

endif
# ----------- platform specific part ends

export RM
export LDFLAGS

# C++ compiler (usually g++)
export CC = gcc
export CXX = g++

# Defines.
#
# Automatic defines: Automatically defined by the compiler in the corresponding environment.
# __WIN32__, __WIN32, _WIN32, WIN32 : defined in Win32 environment
# __DJGPP__ : defined by DJGPP
# _MACOS_ : ???
# __OS2__ : ???
#
# Platform: use _exactly_ one of the following:
# LINUX : Linux platform
# __WIN32__ : Win32 platform (automatic, no need to define)
#
# Multimedia interface: use ONLY _one_ of the following:
# SDL : compile the SDL version of Legacy (use SDL for multimedia interface, SDL_mixer for music)
#
# Miscellaneous options: use as many as you like
# NO_SHADERS : do not include support for GLSL shaders in the build
# NO_MIXER   : do not include SDL_mixer in the build


TOP := $(abspath .)
export TOP
export CF += -std=c++0x -fpermissive -Wall $(platform) $(interface) $(linkage) \
	-DTNL_STUB_BUILD -DHAVE_OPENAL -DHAVE_TTF -D_USE_MATH_DEFINES \
	-I$(TOP)/include -I$(TOP)/include/core -I$(TOP)/include_stubs -I$(TOP)/include/hardware \
	-I$(TOP)/thirdparty/zdbsp -I$(TOP)/thirdparty/umapinfo

INCLUDES = -I$(TOP)/include -I$(TOP)/include/core -I$(TOP)/include_stubs -I$(TOP)/include/hardware
CFLAGS = $(CF)

# linker
export LD = $(CXX)

export objdir = objs


export engine_objects = \
	$(objdir)/g_game.o \
	$(objdir)/g_state.o \
	$(objdir)/g_demo.o \
	$(objdir)/g_input.o \
	$(objdir)/g_type.o \
	$(objdir)/g_level.o \
	$(objdir)/g_mapinfo.o \
	$(objdir)/g_map.o \
	$(objdir)/g_player.o \
	$(objdir)/g_team.o \
	$(objdir)/g_think.o \
	$(objdir)/g_actor.o \
	$(objdir)/g_pawn.o \
	$(objdir)/g_decorate.o \
	$(objdir)/p_tick.o \
	$(objdir)/gl_bsp.o \
	$(objdir)/bsp_compiler.o \
	$(objdir)/headless.o \
	$(objdir)/g_umapinfo.o \
	$(objdir)/chex.o \
	$(objdir)/p_extnodes.o \
	$(objdir)/p_setup.o \
	$(objdir)/p_saveg.o \
	$(objdir)/p_effects.o \
	$(objdir)/p_spec.o \
	$(objdir)/p_events.o \
	$(objdir)/p_floor.o \
	$(objdir)/p_plats.o \
	$(objdir)/p_ceilng.o \
	$(objdir)/p_doors.o \
	$(objdir)/p_genlin.o \
	$(objdir)/p_things.o \
	$(objdir)/p_lights.o \
	$(objdir)/p_switch.o \
	$(objdir)/p_polyobj.o \
	$(objdir)/a_action.o \
	$(objdir)/p_pspr.o \
	$(objdir)/p_hpspr.o \
	$(objdir)/p_xpspr.o \
	$(objdir)/p_enemy.o \
	$(objdir)/p_henemy.o \
	$(objdir)/p_xenemy.o \
	$(objdir)/ai_mobjinfo.o \
	$(objdir)/ai_states.o \
	$(objdir)/acs.o \
	$(objdir)/t_oper.o \
	$(objdir)/t_parse.o \
	$(objdir)/t_prepro.o \
	$(objdir)/t_spec.o \
	$(objdir)/t_vari.o \
	$(objdir)/t_script.o \
	$(objdir)/t_func.o \
	$(objdir)/p_map.o \
	$(objdir)/p_maputl.o \
	$(objdir)/p_sight.o \
	$(objdir)/p_telept.o \
	$(objdir)/p_camera.o \
	$(objdir)/p_user.o \
	$(objdir)/p_inter.o \
	$(objdir)/am_map.o \
	$(objdir)/menu.o \
	$(objdir)/f_finale.o \
	$(objdir)/wi_stuff.o \
	$(objdir)/st_lib.o \
	$(objdir)/st_stuff.o \
	$(objdir)/hu_stuff.o \
	$(objdir)/m_cheat.o \
	$(objdir)/m_statedump.o \
	$(objdir)/p_fab.o \
	$(objdir)/p_hacks.o \
	$(objdir)/d_items.o \
	$(objdir)/d_main.o \
	$(objdir)/dstrings.o \
	$(objdir)/acbot.o \
	$(objdir)/b_look.o \
	$(objdir)/b_game.o \
	$(objdir)/b_bot.o \
	$(objdir)/b_path.o \
	$(objdir)/widget.o \
	$(objdir)/menudef.o \
	$(objdir)/SoftwareRenderBackend.o

export util_objects = \
	$(objdir)/command.o \
	$(objdir)/console.o \
	$(objdir)/dehacked.o \
	$(objdir)/mnemonics.o \
	$(objdir)/m_argv.o \
	$(objdir)/m_archive.o \
	$(objdir)/m_bbox.o \
	$(objdir)/m_dll.o \
	$(objdir)/m_misc.o \
	$(objdir)/m_random.o \
	$(objdir)/md5.o \
	$(objdir)/parser.o \
	$(objdir)/vfile.o \
	$(objdir)/wad.o \
	$(objdir)/w_wad.o \
	$(objdir)/z_ascache.o \
	$(objdir)/z_cache.o \
	$(objdir)/z_zone.o

# m_fixed, m_swap and tables live in util_base/ (the CMake util_base library).
export util_base_objects = \
	$(objdir)/compat.o \
	$(objdir)/compat_deh.o \
	$(objdir)/compat_detect.o \
	$(objdir)/compat_mbf.o \
	$(objdir)/demo_format.o \
	$(objdir)/mserv.o \
	$(objdir)/netchat.o \
	$(objdir)/netfile.o \
	$(objdir)/netfile_core.o \
	$(objdir)/netrepair.o \
	$(objdir)/netserver.o \
	$(objdir)/netstate.o \
	$(objdir)/netticcmd.o \
	$(objdir)/netwait.o \
	$(objdir)/palettecopy.o \
	$(objdir)/botcfg.o \
	$(objdir)/m_fixed.o \
	$(objdir)/m_swap.o \
	$(objdir)/tables.o

export audio_objects = \
	$(objdir)/qmus2mid.o \
	$(objdir)/s_sound.o \
	$(objdir)/s_sndseq.o \
	$(objdir)/sounds.o

export video_objects = \
	$(objdir)/md3.o \
	$(objdir)/png.o \
	$(objdir)/jpeg.o \
	$(objdir)/screen.o \
	$(objdir)/v_video.o \
	$(objdir)/r_font.o \
	$(objdir)/r_render.o \
	$(objdir)/r_bsp.o \
	$(objdir)/r_data.o \
	$(objdir)/r_draw.o \
	$(objdir)/r_draw8.o \
	$(objdir)/r_draw16.o \
	$(objdir)/r_main.o \
	$(objdir)/r_plane.o \
	$(objdir)/r_segs.o \
	$(objdir)/r_sky.o \
	$(objdir)/r_skygen.o \
	$(objdir)/r_splats.o \
	$(objdir)/r_sprite.o \
	$(objdir)/r_things.o \
	$(objdir)/r_corona.o \
	$(objdir)/r_skin.o \
	$(objdir)/r_fogwater.o \
	$(objdir)/r_anim.o \
	$(objdir)/oglrenderer.o \
	$(objdir)/oglshaders.o \
	$(objdir)/oglhelpers.o \
	$(objdir)/hw_gbuffer.o \
	$(objdir)/hw_postfx.o \
	$(objdir)/hw_lightdefs.o \
	$(objdir)/hw_quadbatch.o \
	$(objdir)/hw_shadowmap.o

export net_objects = \
	$(objdir)/n_interface.o \
	$(objdir)/n_connection.o \
	$(objdir)/n_netfil.o \
	$(objdir)/n_netrepair.o \
	$(objdir)/n_netwait.o \
	$(objdir)/n_mserv.o \
	$(objdir)/EnetNetworkAdapter.o \
	$(objdir)/sv_main.o \
	$(objdir)/sv_cmds.o \
	$(objdir)/cl_main.o

export sdl_objects = \
	$(objdir)/endtxt.o \
	$(objdir)/i_cdmus.o \
	$(objdir)/i_main.o \
	$(objdir)/i_net.o \
	$(objdir)/i_sound.o \
	$(objdir)/i_system.o \
	$(objdir)/i_video.o


export grammar_objects = \
	$(objdir)/ntexture.parser.o \
	$(objdir)/ntexture.lexer.o \
	$(objdir)/decorate.parser.o \
	$(objdir)/decorate.lexer.o \
	$(objdir)/parser_driver.o


objects = $(engine_objects) $(util_objects) $(util_base_objects) $(audio_objects) $(video_objects) \
	$(net_objects) $(sdl_objects) $(grammar_objects)


SUBDIRS = engine util util_base audio video net grammars tools


# explicit rules
.PHONY	: all mkdirobjs clean depend docs wad versionstring tnl sdl $(SUBDIRS)


all	: mkdirobjs $(exename)

mkdirobjs:
	mkdir -p objs

clean	:
	$(RM) $(objects)

$(SUBDIRS):
	$(MAKE) -C $@

depend:
	$(MAKE) -C engine depend
	$(MAKE) -C video depend
	$(MAKE) -C audio depend
	$(MAKE) -C util depend
	$(MAKE) -C net depend
	$(MAKE) -C grammars depend
	$(MAKE) -C interface/sdl depend
	$(MAKE) -C tools depend

docs	: Doxyfile
	doxygen

wad	: tools
	$(MAKE) -C wad

sdl	:
	$(MAKE) -C interface/sdl

versionstring:
	$(CC) -c $(CFLAGS) -DSVN_REV=\"$(shell svn info 2>/dev/null | sed -n 's/Revision: //p')\" engine/d_main.cpp -o objs/d_main.o



# TNL
ifdef TNL
tnl	:
	@echo "Building TNL using source tree at $(TNL)..."
	ln -sf $(TNL)/tnl include
	patch -d $(TNL) -p0 < libtnl_patch.diff
	make -C $(TNL)/libtomcrypt
	make -C $(TNL)/tnl
	mv $(TNL)/tnl/libtnl.a .
	mv $(TNL)/libtomcrypt/libtomcrypt.a .
	@echo "Finished building TNL."
else
tnl	:
	@echo "Usage: make tnl TNL=path_to_tnl_source"
endif


# Not named "thirdparty": that directory exists, so make would treat the target as up to date.
thirdparty-libs:
	$(MAKE) -C thirdparty

ifdef DYNAMIC
# main program
$(exename) : engine util util_base audio video net sdl grammars thirdparty-libs versionstring
	$(LD) $(LDFLAGS) $(objects) thirdparty/libzdbsp.a thirdparty/libumapinfo.a $(LIBS) -o $@
else
# all in one
$(exename) : engine util util_base audio video net sdl grammars thirdparty-libs versionstring
	$(LD) $(LDFLAGS) $(objects) thirdparty/libzdbsp.a thirdparty/libumapinfo.a $(LIBS) $(OPENGLLIBS) -o $@
endif

#============================================================================
# Test Targets
#============================================================================

.PHONY: test smoke_test test_fixed_t test_save_load test_mapinfo test_tnl_packets all_tests

# Run all tests: smoke test + unit tests
test: $(exename)
	@echo "========================================"
	@echo "Running Doom Legacy Test Suite"
	@echo "========================================"
	@echo ""
	@echo "[Smoke Tests]"
	@./scripts/smoke_test.sh && echo "Smoke tests passed" || (echo "Smoke tests FAILED"; exit 1)
	@echo ""
	@echo "[Unit Tests]"
	@if [ -f build/test_fixed_t ]; then \
		./build/test_fixed_t && echo "fixed_t tests passed" || (echo "fixed_t tests FAILED"; exit 1); \
	else \
		echo "Warning: test_fixed_t not built (run 'cmake build && make -C build test_fixed_t' first)"; \
	fi
	@if [ -f build/test_mapinfo ]; then \
		./build/test_mapinfo && echo "mapinfo tests passed" || (echo "mapinfo tests FAILED"; exit 1); \
	else \
		echo "Warning: test_mapinfo not built"; \
	fi
	@if [ -f build/test_tnl_packets ]; then \
		./build/test_tnl_packets && echo "tnl_packet tests passed" || (echo "tnl_packet tests FAILED"; exit 1); \
	else \
		echo "Warning: test_tnl_packets not built"; \
	fi
	@echo ""
	@echo "[Integration Tests]"
	@if [ -f build/test_save_load ]; then \
		./build/test_save_load && echo "save_load tests passed" || (echo "save_load tests FAILED"; exit 1); \
	else \
		echo "Warning: test_save_load not built"; \
	fi
	@echo ""
	@echo "========================================"
	@echo "All tests passed!"
	@echo "========================================"

# Run just the smoke test
smoke_test: $(exename)
	@./scripts/smoke_test.sh

# Run just the fixed_t unit tests
test_fixed_t:
	@if [ -f build/test_fixed_t ]; then \
		./build/test_fixed_t; \
	else \
		echo "Building test_fixed_t..."; \
		cmake -B build && cmake --build build --target test_fixed_t; \
		./build/test_fixed_t; \
	fi

# Run save/load integration tests
test_save_load:
	@if [ -f build/test_save_load ]; then \
		./build/test_save_load; \
	else \
		echo "Building test_save_load..."; \
		cmake -B build && cmake --build build --target test_save_load; \
		./build/test_save_load; \
	fi

# Run mapinfo unit tests
test_mapinfo:
	@if [ -f build/test_mapinfo ]; then \
		./build/test_mapinfo; \
	else \
		echo "Building test_mapinfo..."; \
		cmake -B build && cmake --build build --target test_mapinfo; \
		./build/test_mapinfo; \
	fi

# Run TNL packet unit tests
test_tnl_packets:
	@if [ -f build/test_tnl_packets ]; then \
		./build/test_tnl_packets; \
	else \
		echo "Building test_tnl_packets..."; \
		cmake -B build && cmake --build build --target test_tnl_packets; \
		./build/test_tnl_packets; \
	fi

# Alias for running all tests
all_tests: test
