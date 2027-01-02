// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: oglrenderer.hpp 524 2008-01-20 23:48:31Z jussip $
//
// Copyright (C) 2006-2007 by DooM Legacy Team.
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
/// \brief OpenGL renderer.

#ifndef oglrenderer_hpp_
#define oglrenderer_hpp_

// Fix GCC 13+ / MinGW-w64 header conflicts
#ifdef __MINGW32__
// Prevent GCC from declaring conflicting _xgetbv and __cpuidex
// Let MinGW-w64's intrin-impl.h provide the compatible versions
# define _XSAVEINTRIN_H_INCLUDED 1
# define _XGETBV_DEFINED 1
# define __CPUID_H 1
# define _CPUID_H_INCLUDED 1
// Workaround for GCC 13 + MinGW-w64 __cpuidex redeclaration issue
# define __GNUC_GNU_INLINE__ 1
# ifdef __cpuidex
#  undef __cpuidex
# endif
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wattributes"
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#ifdef __MINGW32__
# pragma GCC diagnostic pop
#endif

#include<GL/gl.h>
#include<GL/glext.h>

// Point-parameter entry points come from GLEW. Call sites use safe::PointParameterf
// and safe::PointParameterfv in safe/gl.h.

// SDL surface struct is always provided by SDL headers (1 or 2).
// Don't define a dummy - rely on SDL headers being present.
#include<GL/glu.h>

#include <cstddef>
#include <map>
#include <tuple>
#include <unordered_map>
#include <array>
#include <vector>
#include"vect.h"
#include"r_defs.h"
#include <vector>
#include "hardware/hw_liquid.h"
#include "hardware/hw_water.h"
#include "r_water.h"
class PlayerPawn;
namespace solid { struct light_t; }
namespace bend { struct field_t; }

class PlayerInfo;
class Material;
class Actor;
struct fline_t;

struct quadtexcoord {
  GLfloat l = 0;
  GLfloat r = 0;
  GLfloat t = 0;
  GLfloat b = 0;
};

struct quad {
  Material *m = nullptr;
  struct quadtexcoord t;
  vertex_t *v1 = nullptr;
  vertex_t *v2 = nullptr;
  GLfloat bottom = 0;
  GLfloat top = 0;
  int lightlevel = 0; // Sector light level for this quad
  float cmr = 0, cmg = 0, cmb = 0; // Sector colormap tint multipliers (1.0 = no tint)
  GLfloat bottom2 = 0, top2 = 0; // what the end at v2 has more than the one at v1 (slopes)
};

/// A single dynamic light valid for one rendered frame.
struct FrameLight {
  float x = 0, y = 0, z = 0; ///< World position
  float r = 0, g = 0, b = 0; ///< Light color (0-1)
  float radius = 0; ///< Attenuation radius in world units
  bool  isProjectile = false; ///< True for missile/explosion sprites — enables corona flicker
  // --- setcorona() style control (defaults keep the old behaviour) ---
  bool  corona = true;     ///< Emit a corona billboard (SPLGT_corona)
  bool  dynamic = true;    ///< Light the surroundings (SPLGT_dynamic)
  bool  ownCorona = false; ///< Corona has its own colour/size (cr,cg,cb,cradius)
  float cr = 1, cg = 1, cb = 1, cradius = 0;
  unsigned char ltype = 0; ///< SPLT_* type nibble (0xF0 mask): flicker style
  float calpha = 1.0f;     ///< corona colour alpha (intensity), 0-1
  float coronaz = 1e9f;    ///< corona height (1.x: centre of the emitting sprite); 1e9 = use z
  unsigned objid = 0;      ///< actor-dependent id (flicker phase / pattern index)
  int   sec = -1;          ///< index of the sector holding the emitting actor (-1: none)
  float zoff = 1e9f;       ///< light height above the actor's feet (1e9 = unset: use half height)
};

/// \brief OpenGL renderer.
/*!
  This is an attempt at creating a new OpenGL renderer for Legacy.
  The basic idea is that ALL rendering related stuff is kept inside
  this one class. Avoid intertwingling at all costs! Otherwise we
  just get a huge mess.

  There are two basic rendering modes. The first is the 3D mode for
  rendering level graphics. The second is 2D mode for drawing HUD
  graphics, menus, the console etc.

  The renderer should work regardless of screen aspect ratio. This
  should make people with widescreen monitors happy.
*/
class OGLRenderer
{
  double seen_model[16] = {}, seen_proj[16] = {}; ///< of the view drawn last
  GLint seen_port[4] = {};

  friend class spritepres_t;
  friend class ShaderProg;
private:
  bool  workinggl = false; ///< Do we have a working OpenGL context?
  GLfloat glversion = 0; ///< Current (runtime) OpenGL version (major.minor).

  SDL_Window *screen = nullptr; ///< Main screen window (SDL2)
  void PictureSize(int &w, int &h) const;
  SDL_GLContext glCtx = nullptr; ///< OpenGL context (SDL2)
  GLint viewportw = 0; ///< Width of current viewport in pixels.
  GLint viewporth = 0; ///< Height of current viewport in pixels.

  bool consolemode = true; ///< Are we drawing 3D level graphics or 2D console graphics.

  class Map *mp = nullptr; ///< Map to be rendered
  subsector_t *curssec = nullptr; ///< The gl subsector the camera is in.
  GLfloat x = 0, y = 0, z = 0; ///< Location of camera.
  GLfloat theta = 0; ///< Rotation angle of camera in degrees.
  GLfloat phi = 0; ///< Up-down rotation angle of camera in degrees.

  GLfloat fov = 90.0f; ///< Field of view in degrees.

  fixed_t fr_cx, fr_cy; // Tip of current viewing frustum.
  fixed_t fr_lx, fr_ly; // Left edge of frustum.
  fixed_t fr_rx, fr_ry; // Right edge of frustum.

  GLfloat hudar = 4.0f / 3.0f; ///< HUD aspect ratio.
  GLfloat screenar = 1.0f; ///< Aspect ratio of the physical screen (monitor).
  GLfloat viewportar = 1.0f; ///< Aspect ratio of current viewport.

  RGB_t *palette = nullptr; ///< Converting palette data to OGL colors.

  // Dynamic lights collected at the start of each 3D frame.
  std::vector<FrameLight> framelights;   ///< lights that illuminate geometry (dynamic)
  std::vector<FrameLight> coronalights;  ///< lights that draw a corona billboard
  // Spatial grid over framelights (cell = LG_CELL units): per-poly overlay tests only nearby lights.
  static constexpr float LG_CELL = 128.0f;
  std::vector<std::vector<int>> lg_cells;
  std::vector<int> lg_always;           ///< lights too large for the grid
  float lg_minx = 0, lg_miny = 0;
  int lg_w = 0, lg_h = 0;
  mutable std::vector<unsigned> lg_stamp;
  mutable unsigned lg_cur = 0;
  void BuildLightGrid();
  // Light-to-camera line-of-sight results kept across frames (see the visibility loop in Render3DView).
  struct BlkEntry {
      bool blocked = false;
      unsigned frame = 0;
      BlkEntry() = default;
      BlkEntry(bool blocked_, unsigned frame_) : blocked(blocked_), frame(frame_) {}
  };
  mutable std::map<std::tuple<float, float, float>, BlkEntry> blk_persist;
  mutable unsigned blk_frame = 0;
  mutable float blk_cam[3] = {1e30f, 1e30f, 1e30f};
  mutable const void *blk_map = nullptr;
  void CollectDynamicLights(class Actor *pov);
  /// 1.x-style per-pixel dynamic light: additive radial lightmap over a lit surface.
  void DrawDynLightOverlay(const float *verts, int n, float nx, float ny, float nz, bool wall) const;
  void AccumDynLight(float px, float py, float pz, float &r, float &g, float &b) const;
  /// Transform framelights to eye-space and upload as shader uniforms.
  void SetShaderDynamicLights(class ShaderProg *prog) const;

  // Blob shadow system.
  GLuint shadowTex = 0; ///< Circular gradient texture for blob shadows.
  void InitShadowTexture();

  // Corona system.
  GLuint coronaTex = 0; ///< Wide Gaussian glow texture for corona halos.
  void InitCoronaTexture();

  // Matrix UBO (GL 3.1+) — eliminates per-surface glGetFloatv stalls
  GLuint matrix_ubo = 0;
  GLfloat cached_mv[16] = {}; ///< Cached modelview matrix (column-major)
  GLfloat cached_proj[16] = {}; ///< Cached projection matrix (column-major)

  // Shadow map state (Phase 2.3)
  bool  shadow_active = false; ///< True when a shadow caster was found this frame.
  int   shadow_caster_idx = -1; ///< Index into framelights[] of the shadow caster (-1 = none).

  // Per-subsector fog parameters cached for shader use
  GLfloat fog_color[3] = {};
  GLfloat fog_start = 0, fog_end = 0;

  // Fog state caching to skip redundant glEnable/Disable per subsector
  GLboolean last_fog_enabled = 0;
  int last_fog_lightlevel = -1;
  GLfloat last_fog_start = 0, last_fog_end = 0;

  // Texture bind tracking to skip redundant GLUse() calls
  mutable Material *current_material = nullptr;

  /// \name Static world geometry batching
  /// During the BSP walk, plain (shader-less) flat and wall draws are collected per
  /// material and issued as a few large draws afterwards, which is far cheaper for the
  /// driver than one immediate-mode draw per polygon.
  //@{
  struct BatchVert {
      float x = 0, y = 0, z = 0, r = 0, g = 0, b = 0, a = 0, s = 0, t = 0, turn = 0; ///< \a turn is for sprites, see solid::Use()
      BatchVert() = default;
      BatchVert(float x_, float y_, float z_, float r_, float g_, float b_, float a_, float s_, float t_, float turn_ = 0)
          : x(x_), y(y_), z(z_), r(r_), g(g_), b(b_), a(a_), s(s_), t(t_), turn(turn_) {}
  };
  struct OvlVert {
      float x = 0, y = 0, z = 0, r = 0, g = 0, b = 0, a = 0, s = 0, t = 0;
      OvlVert() = default;
      OvlVert(float x_, float y_, float z_, float r_, float g_, float b_, float a_, float s_, float t_)
          : x(x_), y(y_), z(z_), r(r_), g(g_), b(b_), a(a_), s(s_), t(t_) {}
  };
  struct BatchBucket
  {
      Material *m = NULL; ///< NULL = this item is a light-overlay run (in 'ov')
      bool soft = false;  ///< sprites that fade where they touch something
      int water = -1;     ///< the surface of one of the waters
      int liquid = -1;    ///< the number of its pool
      float fog[3] = {0, 0, 0};
      std::vector<BatchVert> v;
      std::vector<OvlVert> ov;
      void Begin(Material *of, int of_water) { m = of; water = of_water; }
      bool Is(const Material *of, int of_water) const { return m == of && water == of_water; }
  };
  mutable bool batching = false;
  mutable bool batch_ordered = false; ///< current surface blends with what is behind it: keep it (and its overlay) in draw order
  int batch_water = -1; ///< the current surface is that of one of the waters
  WaterSurfaces waters; ///< those in this view
  int WaterNumber(const struct ffloor_t *f);
  void FindEyeWater();
  bool liquids_move = false; ///< they are being drawn with their shader
  int batch_liquid = -1; ///< the current surface is the floor of this pool
  LiquidSurfaces liquids;
  unsigned liquid_level = 0, liquid_levels = 0; ///< the one they know, and how many there have been
  void FindLiquids();
  int FallNumber(Material *m, float foot, float top, const sector_t *front);
  int PoolNumber(const subsector_t *ss, Material *m);
  void DrawBuckets(int kind) const;
  bool LiquidLight() const;
  void DrawLiquids(const int (&port)[4]);
  void DrawLightRun(const std::vector<OvlVert> &v) const;
  mutable std::vector<BatchBucket> batch_list;
  mutable std::unordered_map<unsigned long long, size_t> batch_index;
  mutable std::array<std::vector<OvlVert>, 2> ovl_batch; ///< the second one is for liquids
  mutable std::vector<BatchBucket> masked_runs; ///< transparent walls: kept in draw order, drawn after opaque + overlays
  void BatchBegin() const;
  void BatchFlush(bool transparent = false) const;
  void BatchAddPoly(Material *m, const BatchVert *pv, int n, bool masked = false) const;
  void BatchDrawBucket(BatchBucket &b, size_t first = 0, size_t count = size_t(-1)) const;
  //@}

  /// \name Sprite batching
  /// While sprite_collect is set, DrawSpriteItem() only records the quad; SpriteFlush()
  /// then draws opaque sprites per material and translucent ones far to near.
  //@{
  struct SpriteQuad { Material *m = nullptr; float alpha = 0; float depth = 0; BatchVert v[4]; float x = 0, y = 0, z = 0; bool soft = false;
                      const bend::field_t *field = nullptr; float amount = 0; }; ///< bent that far towards another picture
  mutable bool sprite_collect = false;
  mutable std::vector<SpriteQuad> sprite_quads;
  void SpriteFlush();
  void AddBentQuad(std::vector<BatchVert> &v, const SpriteQuad &q) const;
  /// Items that are drawn as models of blocks, see hw_block.h.
  struct BlockItem {
      Material *m = nullptr;
      float x = 0, y = 0, z = 0, yaw = 0, bright = 0;
      int kind = 0;
      BlockItem() = default;
      BlockItem(Material *m_, float x_, float y_, float z_, float yaw_, float bright_, int kind_)
          : m(m_), x(x_), y(y_), z(z_), yaw(yaw_), bright(bright_), kind(kind_) {}
  };
  std::vector<BlockItem> block_items;
  void DrawBlockItems();
  typedef std::vector<std::pair<float, const FrameLight *>> near_t;
  void TakeLamps(near_t &found, solid::light_t &light) const;
  bool UseSolid(Material *m, const BatchVert *v, size_t count) const;
  float view_mv[16] = {};    ///< the view that the sprites and lights are in, also while the weapon is drawn
  bool draw2d_solid = false; ///< this is the weapon
  float draw2d_turn = 0;     ///< and how far it is turned to the right, as a sine
  /// The weapon in somebody's hands follows a little late when they turn.
  struct HandLag { float yaw = 0, time = -1; };
  std::map<const PlayerPawn *, HandLag> hand_lag;
  float LagOfHands(const PlayerPawn *p);

  // See-through sprites have to be drawn among the see-through surfaces, far to near.
  // The surfaces are collected in BSP order, so a sprite's place is where its subsector was.
  struct MaskedPoly {
      size_t run = 0, first = 0;
      bool flat = false;
      float z = 0; ///< its first vertex in masked_runs
      MaskedPoly() = default;
      MaskedPoly(size_t run_, size_t first_, bool flat_, float z_) : run(run_), first(first_), flat(flat_), z(z_) {}
  };
  mutable std::vector<MaskedPoly> masked_polys;                 ///< in draw order
  std::vector<int> node_at, leaf_at, leaf_end; ///< masked_polys.size() when the BSP walk got there, -1 = not visited
  std::vector<SpriteQuad> trans_quads;         ///< see-through sprites, waiting for BatchFlush(true)
  size_t SpritePlace(const SpriteQuad &q) const; ///< the masked poly it has to be drawn before
  //@}

  void UploadMatrixUBO();
  void DrawBlobShadow(class Actor *thing) const;
  void DrawAllBlobShadows() const;
  void DrawOutlineShadows() const;
  void DrawAllSplats() const;
  void DrawAllCoronas() const;  ///< Draw additive corona halos at dynamic light positions.

  void RenderBSPNode(int nodenum); ///< Render level using BSP.
  void RenderGLSubsector(int num);
  /// Where the light of a shadow map is, how far it reaches, and the side of the cube, or -1.
  struct ShadowReach {
      float x = 0, y = 0, radius = 0;
      int face = -1;
      ShadowReach() = default;
      ShadowReach(float x_, float y_, float radius_, int face_) : x(x_), y(y_), radius(radius_), face(face_) {}
  } shadow_reach;
  bool ShadowReaches(const bbox_t &box) const;
  void RenderShadowBSPNode(int nodenum);
  void RenderShadowSubsector(int num);
  void RenderGlSsecPolygon(subsector_t *ss, GLfloat height, Material *tex, bool isFloor, GLfloat xoff=0.0, GLfloat yoff=0.0, int lightlevel=255, const struct slope_t *slope=NULL);
  void RenderGLSeg(int num);
  /// \p at: the sector it stands in, if not that of its sidedef (polyobjects).
  void RenderGLSeg(seg_t *s, sector_t *at = NULL);
  /// Hexen's swinging and sliding doors: those standing in a subsector, or (-1) all not drawn yet.
  void RenderPolyobjs(int ssec);
  std::vector<bool> polyobj_drawn; ///< in this view
  void GetSegQuads(seg_t *s, sector_t *at, quad &u, quad &m, quad &l) const;
  void DrawSingleQuad(Material *m, vertex_t *v1, vertex_t *v2, GLfloat lower, GLfloat upper, GLfloat texleft=0.0, GLfloat texright=1.0, GLfloat textop=0.0, GLfloat texbottom=1.0, int lightlevel=255, float cmr=1.0f, float cmg=1.0f, float cmb=1.0f, const float *ends=NULL) const;
  void SlopeSegQuads(const seg_t *s, quad &u, quad &m, quad &l) const;
  void DrawSingleQuad(const quad *q) const;

  void DrawSimpleSky();
  void DrawFountains() const;
  // ZDoom's stacked sectors: what is above is drawn first, from a camera moved there, and shows where
  // the ceiling is left out.  As with occlusion, the last frame tells if such a ceiling is in view.
  int stack_drawn = -1;          ///< index of Map::stacks behind this view, or -1
  bool in_stack = false;         ///< drawing the upper part
  int stack_seen = -1;           ///< the nearest one met while drawing
  float stack_seen_dist = 0;
  std::map<int, int> stack_last; ///< stack_seen of the last frame, by player number
  bool StackOpen(const sector_t *s) const;
  bool UseGeneratedSky();
  GLuint skygen_tex = 0;       ///< the picture of r_skygen.cpp
  unsigned skygen_serial = 0;  ///< and which one it is

  void CalculateFrustum();

  // Occlusion culling (1.x HWR_ClipSolidWallSegment style): a front-to-back
  // pre-pass over the BSP marks the nodes/subsectors that are not hidden behind
  // solid walls; the back-to-front draw pass then skips everything else.
  bool occ_on = false; ///< Occlusion pre-pass active this frame.
  float occ_fx = 0, occ_fy = 0, occ_scale = 0; ///< View direction and column scale.
  int occ_margin = 0; ///< Column shrink for solid fills (pitch error).
  int occ_uncovered = 0; ///< Screen columns not yet covered.
  mutable int dbg_ovl_calls = 0, dbg_ovl_floor = 0, dbg_ovl_polys = 0, dbg_ovl_noframe = 0, dbg_ovl_rejd = 0, dbg_flat_draws = 0, dbg_flat_dyn = 0, dbg_flat_shader = 0, dbg_rb_occrej = 0, dbg_rb_frustrej = 0, dbg_rb_visrej = 0, dbg_rb_drawn = 0;
  mutable double dbg_t_overlay = 0, dbg_t_bsp = 0, dbg_t_occ = 0, dbg_t_shadow = 0, dbg_t_flat = 0, dbg_t_wall = 0, dbg_t_ff = 0, dbg_t_flush = 0, dbg_t_frame = 0, dbg_t_vis = 0, dbg_t_actors = 0, dbg_t_blob = 0, dbg_t_corona = 0, dbg_t_pre = 0;  ///< ms per frame
  ///<  per-frame diagnostics for the statedump harness
  struct OccWall {
      float x1 = 0, y1 = 0, x2 = 0, y2 = 0, lo = 0, hi = 0;
      OccWall() = default;
      OccWall(float x1_, float y1_, float x2_, float y2_, float lo_, float hi_)
          : x1(x1_), y1(y1_), x2(x2_), y2(y2_), lo(lo_), hi(hi_) {}
  };
  std::vector<OccWall> occ_midwalls;    ///< two-sided walls with an opaque middle texture: lo..hi is the covered height range
  std::vector<OccWall> occ_walls;       ///< front-facing walls of visited subsectors with their open height range
  std::vector<float> occ_coldepth;      ///< depth of the nearest solid wall per covered column
  std::vector<unsigned char> occ_cols;  ///< 1 = column covered by a solid wall.
  std::vector<unsigned char> occ_nodevis, occ_subvis;
  std::vector<unsigned char> occ_coronavis;     ///< per corona light: its sprite would be drawn (empty: unknown, use depth test)
  std::vector<unsigned char> occ_lightvis;      ///< per framelight: sprite would be drawn (1.x adds its light)
  std::vector<int> occ_suborder, occ_secorder; ///< front-to-back visit order of subsectors / first visit per sector
  int occ_seq = 0;
  mutable int cur_sub_order = -1;              ///< order of the subsector being drawn
  bool LightAllowed(const FrameLight &fl, bool wall) const;
  bool OccProject(float x1, float y1, float x2, float y2, float &c0, float &c1, float *seg = NULL) const;
  bool OccRangeOpen(float c0, float c1) const;
  void OccFill(float c0, float c1, const float *seg = NULL);
  bool OccLineBlocked(float lx, float ly, float lz) const;
  bool OccMidBlocked(float lx, float ly, float lz) const; ///< sight line crosses an opaque two-sided middle texture (1.x hides coronas behind it)
  bool OccPointVisible(float tz, float tx, float halfwidth) const; ///< not hidden behind a nearer solid wall
  bool OccBBoxOpen(const bbox_t &bb) const;
  void OccTraverse(int nodenum);
  void OccSubsector(int num);
  bool BBoxIntersectsFrustum(const struct bbox_t& bbox) const; ///< True if bounding box intersects current view frustum.

public:
  OGLRenderer();
  ~OGLRenderer();
  void LeaveWindow(); ///< Closes OpenGL.  The window stays for the next game.
  bool InitVideoMode(const int w, const int h, const int displaymode);

  void InitGLState();
  void StartFrame();
  void FinishFrame();
  void ClearDrawColorAndLights();
  bool WriteScreenshot(const char *fname = NULL);

  // Profiling counters (reset each frame in StartFrame)
  mutable int frame_wall_quads = 0;
  mutable int frame_flushes = 0;
  mutable int frame_texture_binds = 0;
  mutable int frame_sprite_draws = 0;
  mutable int frame_sprite_batches = 0;
  // Sprite state tracking for batching
  Material *last_sprite_mat = nullptr;
  float last_sprite_alpha = -1.0f;
  int last_sprite_flags = 0;
  // Helper to increment profiling counters from const methods
  void inc_profiling_counters(bool texture_bind);

  bool ReadyToDraw() const { return workinggl; } // Console tries to draw to screen before video is initialized.

  SDL_Window *GetScreen() const { return screen; }

  bool In2DMode() const {return consolemode;}

  void SetGlobalColor(GLfloat *rgba);

  void SetFullScreenViewport();
  void SetViewport(unsigned vp);
  void Setup2DMode();
  void Setup2DMode_Full(); ///< Like Setup2DMode but without HUD aspect-ratio pillarboxing (full screen width).
  void Draw2DGraphic(GLfloat left, GLfloat bottom, GLfloat right, GLfloat top, Material *mat,
		     GLfloat texleft=0.0, GLfloat texbottom=1.0, GLfloat texright=1.0, GLfloat textop=0.0);
  void Draw2DGraphic_Doom(GLfloat x, GLfloat y, Material *tex, int flags);
  void Draw2DGraphicFill_Doom(GLfloat x, GLfloat y, GLfloat width, GLfloat height, Material *tex);
  /// Draw a graphic stretched to the full screen, bypassing the HUD aspect-ratio transform.
  void DrawFullscreenGraphic(Material *mat, float worldwidth, float worldheight);
  void ClearAutomap();
  /// Move the HUD area of a view narrower than 4:3 from the middle to the bottom, and back.
  void BeginHudAtBottom();
  void EndHudAtBottom();
  /// Size in pixels of what the automap covers: 0 for the whole screen.
  int automap_width = 0, automap_height = 0;
  void DrawAutomapLine(const fline_t *line, const int color);

  void Setup3DMode();

  void RenderPlayerView(PlayerInfo *player);
  /// The pixel, from the top of the window, where the view just drawn has this point.
  bool WhereOnScreen(float wx, float wy, float wz, float &x, float &y) const;

  void Render3DView(Actor *pov);
  void DrawPSprites(class PlayerPawn *p);

  enum spriteflag_t
  {
    BLEND_CONST = 0x00,
    BLEND_ADD   = 0x01,
    BLEND_MASK  = 0x03,
    FLIP_X      = 0x10,
    SOFT        = 0x20, ///< smoke or fire: fades where it touches something
    STANDS      = 0x40, ///< on a floor, which makes its feet darker
  };
  // lightlevel: sector light 0-255, or -1 for full brightness
  GLfloat draw2d_tint = 1.0f; ///< grey tint for Draw2DGraphic (weapon sprites)
  void DrawSpriteItem(const vec_t<fixed_t>& pos, Material *t, int flags, GLfloat alpha, int lightlevel = -1, float turn = 0,
                      const bend::field_t *field = NULL, float amount = 0);
  /// How the parts of a move until they are where b has them, see hw_bend.h.
  const bend::field_t *FieldBetween(Material *a, Material *b, bool flip) const;

  void AddBlockItem(const vec_t<fixed_t> &pos, Material *m, angle_t yaw, int lightlevel, int kind);
  bool CheckVis(int fromss, int toss);

  /// Draw the border around viewport.
  /// From a place in the window (0 to 1, down and right) to the 320x200 the menu is drawn in.
  void WindowToMenu(float &x, float &y) const;
  static void DrawViewBorder() {}
  static void DrawFill(int x, int y, int w, int h, int color) {}
  static void FadeScreenMenuBack(unsigned color, int height) {}

  /// Draw full-screen semi-transparent console background, bypassing HUD aspect-ratio centering.
  /// height_frac: fraction of screen height covered (0.0 = none, 1.0 = full screen).
  /// alpha: opacity 0.0 (invisible) to 1.0 (opaque).
  void DrawConsoleBackground(float height_frac, float alpha);

  /// Lay a translucent colour over the whole screen (FraggleScript setfade). Needs 2D mode.
  void DrawTint(float r, float g, float b, float alpha);
};

extern OGLRenderer *oglrenderer;

// Default member initializers must not move these fields.
static_assert(sizeof(quadtexcoord) == 16, "quadtexcoord layout");
static_assert(sizeof(quad) == 72 && offsetof(quad, lightlevel) == 48 && offsetof(quad, top2) == 68, "quad layout");
static_assert(sizeof(FrameLight) == 72 && offsetof(FrameLight, isProjectile) == 28 && offsetof(FrameLight, zoff) == 68, "FrameLight layout");
static_assert(offsetof(OGLRenderer, automap_height) > offsetof(OGLRenderer, automap_width), "OGLRenderer field order");

#endif
