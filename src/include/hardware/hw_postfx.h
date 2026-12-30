// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2024 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Post-processing effects: bloom and SSAO.

#ifndef hw_postfx_h
#define hw_postfx_h 1

#if defined(_WIN32) || defined(__MINGW32__)
#define GLEW_STATIC
#include <GL/glew.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif

class ShaderProg;

/// Corrects the gamma of the finished frame, just before it is shown.
/// The frame about to be shown, width x height from the lower left corner, into a texture.  With MSAA its
/// samples are put together, which some drivers do not do when they only copy.  The texture stays bound.
void CopyFrame(GLuint texture, int width, int height);
void DrawGammaPass(const float gamma[3]);
/// The same for a picture of width x height in the lower left corner of the window: it is enlarged until it
/// fills the window, with black bars where the shapes differ.
void DrawStretchPass(const float gamma[3], int width, int height);

/// Post-processing pipeline: bloom and SSAO.
/// Renders the scene to an FBO, then composites effects before swap.
class PostFX
{
public:
    PostFX();
    ~PostFX();

    /// Allocate FBOs and compile shaders. Call after GL context is ready.
    /// Returns false if FBOs are not supported (effects silently disabled).
    bool Init(int w, int h);

    /// Release all GL resources.
    void Destroy();

    /// Reallocate FBOs when the window is resized.
    void Resize(int w, int h);

    /// The world of one player is drawn next, into the current viewport.  It goes to the scene
    /// FBO if an effect is on.  Weapon, status bar and menus are drawn after EndView, over the
    /// finished picture, so no effect touches them.
    void BeginView();

    /// Run the effects on this view and put it on the screen.  The matrices of the 3D view must
    /// still be set.
    void EndView();

    /// Between BeginView and EndView, with an effect on.
    bool InView() const { return in_view; }

    /// ... and the view also stores normals and colors, for the light pass and reflections.
    bool GBufferBound() const;

    /// Where the view is in the buffers, 0..1: x, y, width, height.
    void Region(GLfloat r[4]) const;

    /// True when at least one effect is enabled and FBOs are ready.
    bool IsActive() const;

    // Accessors for G-buffer initialization (shares textures with scene FBO).
    GLuint GetSceneFBO()      const { return scene_fbo; }
    GLuint GetSceneColorTex() const { return scene_color_tex; }
    GLuint GetSceneDepthTex() const { return scene_depth_tex; }
    int GetWidth()  const { return width; }
    int GetHeight() const { return height; }

private:
    bool fbo_ready;         ///< Init succeeded (FBOs allocated).

    // Scene FBO (full resolution, MRT: attachment 0 = color, attachment 1 = G-buffer normals)
    GLuint scene_fbo;
    GLuint scene_color_tex;
    GLuint scene_depth_tex;
    GLuint gbuf_norm_tex;     ///< View-space normal texture (attachment 1 of scene_fbo; owned here)
    GLuint gbuf_albedo_tex;   ///< Pre-fog diffuse RGB texture (attachment 2 of scene_fbo; Phase 3.1b)

    // Bloom ping-pong FBOs (half resolution)
    GLuint bloom_fbo[2];
    GLuint bloom_tex[2];

    // SSAO FBOs
    GLuint ssao_fbo;
    GLuint ssao_tex;
    GLuint ssao_blur_fbo[2]; ///< at half size
    GLuint ssao_blur_tex[2];

    // SSR FBO (Phase 4.1)
    GLuint ssr_fbo;
    GLuint ssr_tex;

    // Volumetric fog FBO (Phase 4.2)
    GLuint volfog_fbo;
    GLuint volfog_tex;

    // LDR intermediate FBO — tonemapping/bloom write here when FXAA is active (Phase 5.2)
    GLuint ldr_fbo;
    GLuint ldr_tex;

    // God rays FBO (Phase 5.3) — radial-blur light shaft accumulation
    GLuint godrays_fbo;
    GLuint godrays_tex;

    // Screen-quad VAO for fullscreen passes (Phase 1.2)
    GLuint screenquad_vao;
    GLuint screenquad_vbo;

    // Post-processing shaders
    ShaderProg *prog_brightpass;
    ShaderProg *prog_blur_h;
    ShaderProg *prog_blur_v;
    ShaderProg *prog_composite;
    ShaderProg *prog_ssao;
    ShaderProg *prog_ssao_gbuf;     ///< SSAO variant that reads normals from G-buffer (Phase 2.2)
    ShaderProg *prog_ssao_blur;
    ShaderProg *prog_ssao_composite;
    ShaderProg *prog_ssr;           ///< Screen-space reflection ray-march (Phase 4.1)
    ShaderProg *prog_vol_fog;       ///< Volumetric fog analytical pass (Phase 4.2)
    ShaderProg *prog_fxaa;          ///< FXAA anti-aliasing final pass (Phase 5.2)
    ShaderProg *prog_godrays;       ///< Volumetric light shafts radial blur (Phase 5.3)

    int width, height;
    int view_x, view_y, view_w, view_h; ///< the viewport of this view, in pixels
    bool in_view;

    float ssao_kernel[16][3]; ///< 16-sample hemisphere kernel (view-space tangent-space).

    void BuildSSAOKernel();

    /// Allocate one 2D FBO with a single color texture attachment.
    /// Returns false on GL error. fbo and tex receive the allocated names.
    bool CreateColorFBO(GLuint &fbo, GLuint &tex, int w, int h, GLenum fmt = GL_RGBA8);

    /// Draw a unit NDC quad covering [-1,1] in X and Y.
    void RenderFullscreenQuad();

    /// Activate a program for this view.
    void Start(ShaderProg *p);
    /// Draw into the part of an FBO that is this view.  \p div: 2 for the half-size buffers.
    void Target(GLuint fbo, int div = 1);
    /// Clip space back to view space.
    static void InverseProjection(const GLfloat proj[16], GLfloat inv[16]);

    void ApplyEffects();
    void BloomPass(GLuint src);
    void SSAOPass();
    void SSRPass();
    void VolFogPass();
    void FXAAPass();
    bool GodRaysPass(); ///< false: the sun is behind us
    void CompileShaders();
    void DeleteShaders();
};

extern PostFX postfx;

#endif // hw_postfx_h
