/// \file
/// \brief How the software renderer's picture is put into its window.

#ifndef present_h
#define present_h 1

#include <SDL3/SDL.h>

/// The picture stays width:height whatever the window's shape, with black bars.  Enlarged, its
/// pixels stay square-edged and of even size: the pixel-art filter where SDL has it (3.4).
inline bool PresentSetup(SDL_Renderer *renderer, SDL_Texture *picture, int width, int height)
{
    bool sharp = false;
#if SDL_VERSION_ATLEAST(3, 4, 0)
    sharp = SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_PIXELART);
#endif
    if (!sharp && !SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_NEAREST))
        return false;

    return SDL_SetRenderLogicalPresentation(renderer, width, height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

#endif
