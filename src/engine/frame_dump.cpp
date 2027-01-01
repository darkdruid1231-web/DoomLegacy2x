// -framedump FILE -frametic N. See include/frame_dump.h.
#include "frame_dump.h"

#include <cstdio>
#include <cstdlib>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include "g_map.h"
#include "g_player.h"
#include "i_video.h"
#include "screen.h"

static bool parsed = false;
static const char *out_path = NULL;
static int frametic = 1;
static bool gl_arm = false;
static unsigned gl_tic = 0;

static void Parse()
{
    if (parsed)
        return;
    parsed = true;
    if (!FrameDump_Active())
        return;
    for (int i = 1; i < myargc; i++)
    {
        if (!myargv[i])
            continue;
        if (!strcasecmp(myargv[i], "-framedump") && i + 1 < myargc)
            out_path = myargv[i + 1];
        else if (!strcasecmp(myargv[i], "-frametic") && i + 1 < myargc)
            frametic = atoi(myargv[i + 1]);
    }
    if (frametic < 1)
        frametic = 1;
}

/// Leaves the program as I_Quit does: the static destructors would take the sound channels and the
/// textures apart while the sound thread and each other still use them.
static void Leave(int status)
{
    fflush(stdout);
    fflush(stderr);
    _exit(status);
}

static void WriteMeta(int w, int h, int bpp, unsigned tic)
{
    char meta[512];
    snprintf(meta, sizeof meta, "%s.meta", out_path);
    if (FILE *m = fopen(meta, "w"))
    {
        fprintf(m, "tic %u\nw %d\nh %d\nbpp %d\n", tic, w, h, bpp);
        fclose(m);
    }
}

static bool WritePPM(unsigned tic)
{
    if (!out_path || !vid.screens[0] || vid.width <= 0 || vid.height <= 0)
        return false;
    FILE *f = fopen(out_path, "wb");
    if (!f)
        return false;
    const int w = vid.width;
    const int h = vid.height;
    const int bpp = vid.BytesPerPixel > 0 ? vid.BytesPerPixel : 1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    std::vector<unsigned char> row((size_t)w * 3);
    bool ok = true;
    if (bpp == 1)
    {
        RGB_t *pal = vid.GetCurrentPalette();
        const byte *src = vid.screens[0];
        for (int y = 0; y < h && ok; y++)
        {
            const byte *s = src + (size_t)y * (size_t)w;
            for (int x = 0; x < w; x++)
            {
                RGB_t c;
                c.r = c.g = c.b = 0;
                if (pal)
                    c = pal[s[x]];
                row[(size_t)x * 3] = c.r;
                row[(size_t)x * 3 + 1] = c.g;
                row[(size_t)x * 3 + 2] = c.b;
            }
            ok = fwrite(row.data(), 1, row.size(), f) == row.size();
        }
    }
    else
    {
        // Highcolor drawers write 5:5:5. Expand the same way the screen blit does.
        const unsigned short *src = reinterpret_cast<const unsigned short *>(vid.screens[0]);
        for (int y = 0; y < h && ok; y++)
        {
            const unsigned short *s = src + (size_t)y * (size_t)w;
            for (int x = 0; x < w; x++)
            {
                unsigned p = s[x];
                unsigned r = (p >> 10) & 31;
                unsigned g = (p >> 5) & 31;
                unsigned b = p & 31;
                row[(size_t)x * 3] = (unsigned char)((r << 3) | (r >> 2));
                row[(size_t)x * 3 + 1] = (unsigned char)((g << 3) | (g >> 2));
                row[(size_t)x * 3 + 2] = (unsigned char)((b << 3) | (b >> 2));
            }
            ok = fwrite(row.data(), 1, row.size(), f) == row.size();
        }
    }
    fclose(f);
    if (!ok)
        return false;
    WriteMeta(w, h, bpp == 1 ? 8 : 16, tic);
    fprintf(stderr, "framedump: %s tic %u %dx%d\n", out_path, tic, w, h);
    fflush(stderr);
    return true;
}

void FrameDump_AfterFrame(bool level)
{
    Parse();
    if (!out_path || !level)
        return;
    if (ViewPlayers.empty() || !ViewPlayers[0] || !ViewPlayers[0]->mp)
        return;
    unsigned tic = (unsigned)ViewPlayers[0]->mp->maptic;
    if (tic < (unsigned)frametic)
        return;
    if (tic != (unsigned)frametic)
    {
        fprintf(stderr, "framedump: missed at map tic %u (wanted %d)\n", tic, frametic);
        fflush(stderr);
        Leave(2);
    }
    // The GL back buffer is read in FinishFrame, after postfx and before the swap.
    if (rendermode == render_opengl)
    {
        gl_arm = true;
        gl_tic = tic;
        return;
    }
    if (WritePPM(tic))
        Leave(0);
    fprintf(stderr, "framedump: could not write at map tic %u (wanted %d)\n", tic, frametic);
    fflush(stderr);
    Leave(2);
}

bool FrameDump_ConsumeGL(unsigned *tic)
{
    if (!gl_arm)
        return false;
    gl_arm = false;
    if (tic)
        *tic = gl_tic;
    return true;
}

void FrameDump_CommitGL(const unsigned char *bottom_up, int w, int h, unsigned tic)
{
    Parse();
    bool ok = bottom_up && out_path && w > 0 && h > 0;
    FILE *f = ok ? fopen(out_path, "wb") : NULL;
    if (!f)
        ok = false;
    if (ok)
    {
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        const size_t stride = (size_t)w * 3;
        for (int y = h - 1; y >= 0 && ok; y--)
            ok = fwrite(bottom_up + (size_t)y * stride, 1, stride, f) == stride;
        fclose(f);
    }
    if (!ok)
    {
        fprintf(stderr, "framedump: could not write GL frame at map tic %u\n", tic);
        fflush(stderr);
        Leave(2);
    }
    WriteMeta(w, h, 24, tic);
    fprintf(stderr, "framedump: %s tic %u %dx%d gl\n", out_path, tic, w, h);
    fflush(stderr);
    Leave(0);
}
