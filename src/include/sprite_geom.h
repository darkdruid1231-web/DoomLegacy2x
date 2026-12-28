/// \file
/// \brief Where OpenGL stands a sprite on its thing.

#ifndef sprite_geom_h
#define sprite_geom_h 1

/// How far above the thing's origin the top of its sprite is drawn.  1.48.18 hw_main.c
/// HWR_ProjectSprite (FEET_IN_GROUND_TOPOFFSET_FIX): the depth buffer cuts off what is under the
/// floor, so a sprite whose origin is inside it is raised by up to 4 units, never above its height.
inline float SpriteTop(float topoffset, float height)
{
    if (topoffset > 0 && topoffset < height)
        return topoffset + 4 < height ? topoffset + 4 : height;
    return topoffset;
}

#endif
