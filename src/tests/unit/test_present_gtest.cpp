#include <gtest/gtest.h>

#include "present.h"

// A 320x200 picture presented into an output of another shape keeps its own.
static Uint32 Shown(int width, int height, int x, int y)
{
    SDL_Surface *out = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(out);
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 320, 200);
    static Uint32 white[320 * 200];
    SDL_memset(white, 0xFF, sizeof(white));
    SDL_UpdateTexture(t, NULL, white, 320 * sizeof(Uint32));

    EXPECT_TRUE(PresentSetup(r, t, 320, 200));
    SDL_RenderClear(r);
    SDL_RenderTexture(r, t, NULL, NULL);
    SDL_RenderPresent(r);
    Uint8 red = 0, g = 0, b = 0, a = 0;
    SDL_ReadSurfacePixel(out, x, y, &red, &g, &b, &a);

    SDL_DestroyTexture(t);
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(out);
    return red;
}

TEST(Present, AWiderOutputGetsBarsAtTheSides)
{
    EXPECT_EQ(Shown(800, 400, 10, 200), 0u); // 640x400 in the middle
    EXPECT_EQ(Shown(800, 400, 400, 200), 255u);
    EXPECT_EQ(Shown(800, 400, 790, 200), 0u);
}

TEST(Present, ATallerOutputGetsBarsAboveAndBelow)
{
    EXPECT_EQ(Shown(640, 600, 320, 50), 0u);
    EXPECT_EQ(Shown(640, 600, 320, 300), 255u);
    EXPECT_EQ(Shown(640, 600, 320, 550), 0u);
}
