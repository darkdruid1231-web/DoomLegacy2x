// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: cvars.h 570 2009-11-27 23:57:47Z smite-meister $
//
// Copyright (C) 2004-2006 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Console variable declarations.

#ifndef cvars_h
#define cvars_h 1

struct consvar_t;

// misc
extern consvar_t cv_masterserver;
extern consvar_t cv_server1; ///< LAN search addresses, d_clisrv.c:391
extern consvar_t cv_server2;
extern consvar_t cv_server3;
extern consvar_t cv_sv_nexthost;
extern consvar_t cv_smoothnet;
extern consvar_t cv_netstat;

// server info
extern consvar_t cv_servername;
extern consvar_t cv_publicserver;
extern consvar_t cv_allownewplayers;
extern consvar_t cv_maxplayers;
// extern consvar_t cv_maxteams;

// server demo
extern consvar_t cv_playdemospeed;

// server rules
extern consvar_t cv_deathmatch;
extern consvar_t cv_teamplay;
extern consvar_t cv_teamdamage;
extern consvar_t cv_hiddenplayers;

extern consvar_t cv_exitmode;
extern consvar_t cv_allowturbo;
extern consvar_t cv_allowexitlevel;
extern consvar_t cv_instadeath;
extern consvar_t cv_voodoo_mode;
extern consvar_t cv_invul_skymap;
extern consvar_t cv_tired_run;
extern consvar_t cv_drown;
extern consvar_t cv_pickupflash;
extern consvar_t cv_allowjump;
extern consvar_t cv_doordelay;
extern consvar_t cv_intermission;
extern consvar_t cv_intermissiontime;
extern consvar_t cv_fraglimit;
extern consvar_t cv_ctf;
extern consvar_t cv_capturelimit;
extern consvar_t cv_flagreturn;
extern consvar_t cv_domination;
extern consvar_t cv_domscore;
extern consvar_t cv_domposts;
extern consvar_t cv_domtake;
extern consvar_t cv_assault;
extern consvar_t cv_assaultgoals;
extern consvar_t cv_assaulttake;
extern consvar_t cv_assaultready;
extern consvar_t cv_assaulttime;
extern consvar_t cv_assaultwait;
extern consvar_t cv_timelimit;

extern consvar_t cv_jumpspeed;
extern consvar_t cv_fallingdamage;
extern consvar_t cv_allowrocketjump;
extern consvar_t cv_allowautoaim;
extern consvar_t cv_allowmlook;
extern consvar_t cv_allowpause;

extern consvar_t cv_itemrespawn;
extern consvar_t cv_itemrespawntime;
extern consvar_t cv_respawnmonsters;
extern consvar_t cv_respawnmonsterstime;
extern consvar_t cv_fragsweaponfalling;
extern consvar_t cv_bodyqueue_size;
extern consvar_t cv_bodyqueue_monsters;

extern consvar_t cv_gravity;
extern consvar_t cv_nomonsters;
extern consvar_t cv_fastmonsters;
extern consvar_t cv_solidcorpse;
extern consvar_t cv_voodoodolls;
extern consvar_t cv_monbehavior; ///< 1x monsterbehavior
extern unsigned char monster_infight;     ///< monsterinfight::Infight, resolved from cv_monbehavior and DeHackEd
extern unsigned char monster_infight_deh; ///< DeHackEd "Monsters" input (INFT_none when unset)
void MonBehavior_OnChange();
extern consvar_t cv_monster_remember;
extern consvar_t cv_weapon_recoil;
extern consvar_t cv_tele_control;
extern consvar_t cv_slow_react;
extern consvar_t cv_boom_colormap;
extern consvar_t cv_add_hostage;
extern consvar_t cv_hostage_action;
extern consvar_t cv_zerotag;
extern consvar_t cv_enable_friend;
extern consvar_t cv_mbf_dropoff;
extern consvar_t cv_mbf_falloff; ///< 1x falloff (MBF torque)
extern consvar_t cv_mbf_pursuit;
extern consvar_t cv_mbf_staylift;
extern consvar_t cv_monstergravity;         ///< 1x monstergravity (0 Off, 1 MBF, 2 On)
extern consvar_t cv_mbf_monster_avoid_hazard; ///< 1x mon_avoidhazard
extern consvar_t cv_mbf_monster_backing;      ///< 1x mon_backing
extern consvar_t cv_mbf_help_friend;
extern consvar_t cv_mbf_monkeys;
extern consvar_t cv_mbf_distfriend;
extern consvar_t cv_mbf_dogs;
extern consvar_t cv_mbf_dog_jumping;
extern consvar_t cv_monsterfriction; ///< 1x p_enemy.c:242
extern consvar_t cv_doorstuck;       ///< 1x p_enemy.c:251

// client info (server needs to know)
extern consvar_t cv_splitscreen;

// client info shared by players
extern consvar_t cv_cam_dist;
extern consvar_t cv_cam_height;
extern consvar_t cv_cam_speed;

// client input (g_input.cpp)
extern consvar_t cv_grabinput;
extern consvar_t cv_controlperkey;
extern consvar_t cv_usemouse[2];
extern consvar_t cv_mousesensx[2];
extern consvar_t cv_mousesensy[2];
extern consvar_t cv_automlook[2];
extern consvar_t cv_mousemove[2];
extern consvar_t cv_invertmouse[2];
extern consvar_t cv_mouse2port;
#ifdef LMOUSE2
extern consvar_t cv_mouse2opt;
#endif

// client console (console.cpp)
extern consvar_t cons_msgtimeout;
extern consvar_t cons_speed;
extern consvar_t cons_height;
extern consvar_t cons_backpic;
extern consvar_t cons_conwidth;
extern consvar_t cons_alpha;
extern consvar_t cons_logfile;

// client hud (hu_stuff.cpp)
extern consvar_t cv_stbaroverlay;
extern consvar_t cv_framerate;

// client chat (hu_stuff.cpp)
extern consvar_t cv_chatmacro1;
extern consvar_t cv_chatmacro2;
extern consvar_t cv_chatmacro3;
extern consvar_t cv_chatmacro4;
extern consvar_t cv_chatmacro5;
extern consvar_t cv_chatmacro6;
extern consvar_t cv_chatmacro7;
extern consvar_t cv_chatmacro8;
extern consvar_t cv_chatmacro9;
extern consvar_t cv_chatmacro0;

// client audio (s_sound.cpp)
extern consvar_t cv_soundvolume;
extern consvar_t cv_musicvolume;
extern consvar_t cd_volume;
extern consvar_t cv_numChannels;
extern consvar_t cv_stereoreverse;
extern consvar_t cv_surround;
extern consvar_t cv_precachesound;
extern consvar_t cv_rndsoundpitch;
extern consvar_t cv_midi_compress;
extern consvar_t cv_midi_create_program;
extern consvar_t cv_music_source;
extern consvar_t cv_soundfont;

// client renderer
extern consvar_t cv_viewheight;

extern consvar_t cv_scr_width;
extern consvar_t cv_scr_height;
extern consvar_t cv_scr_depth;
extern consvar_t cv_fullscreen;
extern consvar_t cv_aspectratio;
extern consvar_t cv_video_gamma;

extern consvar_t cv_viewsize;
extern consvar_t cv_detaillevel;
extern consvar_t cv_scalestatusbar;
extern consvar_t cv_stretchstatusbar;
extern consvar_t cv_fov;
extern consvar_t cv_gr_fov; ///< doc-specified alias for cv_fov

extern consvar_t cv_screenslink;
extern consvar_t cv_translucency;
extern consvar_t cv_fuzzymode;
extern consvar_t cv_splats;
extern consvar_t cv_maxsplats;
extern consvar_t cv_skygen;
extern consvar_t cv_watereffect;
extern consvar_t cv_fogeffect;
extern consvar_t cv_bloodtime;
extern consvar_t cv_psprites;

// client opengl renderer
extern consvar_t cv_grsolvetjoin;
extern consvar_t cv_grrounddown;
extern consvar_t cv_grcrappymlook;
extern consvar_t cv_grdynamiclighting;
extern consvar_t cv_grstaticlighting;
extern consvar_t cv_grshadows;
extern consvar_t cv_grmblighting;
extern consvar_t cv_grcoronas;
extern consvar_t cv_grcoronasize;
extern consvar_t cv_monball_light;
extern consvar_t cv_granisotropy;
extern consvar_t cv_grpolygonsmooth;
extern consvar_t cv_grmd2;
extern consvar_t cv_grtranswall;
extern consvar_t cv_grfog;
extern consvar_t cv_grfogcolor;
extern consvar_t cv_grfogdensity;
extern consvar_t cv_grnormalmapstrength;
extern consvar_t cv_grcontrast;
extern consvar_t cv_grgammared;
extern consvar_t cv_grgammagreen;
extern consvar_t cv_grgammablue;
extern consvar_t cv_grfiltermode;
extern consvar_t cv_grcorrecttricks;
extern consvar_t cv_grnearclippingplane;
extern consvar_t cv_grfarclippingplane;
extern consvar_t cv_grfiltermode;

// modern graphics quality controls
extern consvar_t cv_vsync;
extern consvar_t cv_fpslimit;
extern consvar_t cv_renderer;
void I_RegisterRendererVar(); ///< cv_renderer starts as what was chosen earlier
bool OGL_QualityFits(); ///< nothing was changed since the preset was chosen
extern consvar_t cv_glquality;
extern consvar_t cv_msaa;

// post-processing effects
extern consvar_t cv_grbloom;
extern consvar_t cv_grbloomthreshold;
extern consvar_t cv_grbloomstrength;
extern consvar_t cv_grssao;
extern consvar_t cv_grssaostrength;
extern consvar_t cv_grdeferred; ///< Enable G-buffer MRT + deferred dynamic light accumulation (Phase 3.1).
extern consvar_t cv_grcubeshadows; ///< Number of deferred lights that receive omnidirectional cube shadow maps (Phase 3.2). 0 = off, 1-4.
extern consvar_t cv_grssr;         ///< Enable screen-space reflections (Phase 4.1). Requires deferred mode.
extern consvar_t cv_grssrstrength; ///< SSR blend strength [0,1] (Phase 4.1).
extern consvar_t cv_grvolfog;      ///< Enable PostFX exponential volumetric fog (Phase 4.2).
extern consvar_t cv_grfxaa;        ///< FXAA anti-aliasing (Phase 5.2).
extern consvar_t cv_grgodrays;         ///< Volumetric light shafts (Phase 5.3).
extern consvar_t cv_grgodraysstrength; ///< God rays blend strength [0,1] (Phase 5.3).
extern consvar_t cv_grsunazimuth;      ///< Sun compass direction in degrees 0–359 (Phase 5.3).
extern consvar_t cv_grsunaltitude;     ///< Sun elevation in degrees 0–89 (Phase 5.3).
extern consvar_t cv_grspecular;    ///< Blinn-Phong specular strength [0,1] (Phase 5.1).
extern consvar_t cv_grgrain;  ///< Strength in percent of the grain that the shader adds to walls and floors.
extern consvar_t cv_grbetween; ///< Monsters bend from one picture to the next.
extern consvar_t cv_grhands; ///< The weapon turns in the player's hands.
extern consvar_t cv_grblocks; ///< Items are models of small blocks, made from their pictures.
extern consvar_t cv_grsoft; ///< Smoke and fire fade where they touch something, and feet are darker.
extern consvar_t cv_grsolid; ///< Sprites look solid: 0 no, 1 light falls on them, 2 they turn between two sides too.
extern consvar_t cv_grredraw; ///< Redraw textures in more detail: 0 no, 1 walls and floors, 2 sprites too.
extern consvar_t cv_grspecularexp; ///< Blinn-Phong specular exponent [4,128] (Phase 5.1).
#endif
