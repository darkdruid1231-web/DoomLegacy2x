/// \file
/// \brief The colours of the players: one list for the menus, teams, controller lights and renderer.
///
/// No SDL and no engine here, so it can be tested on its own.

#ifndef skincolors_h
#define skincolors_h 1

/// The first 11 are those of Doom Legacy 1.x and keep their numbers, which are in config files,
/// saved games and scripts.
#define MAXSKINCOLORS 19

struct SkinColor
{
    const char *name;
    unsigned char light[3]; ///< of a controller, and in the menu
    /// The ramp in place of the green one, from its lightest to its darkest shade; the renderer
    /// takes the closest colours of the palette.  0: an old one, with a ramp of the palette's own.
    unsigned char from[3], to[3];
};

inline const SkinColor &GetSkinColor(int i)
{
    static const SkinColor c[MAXSKINCOLORS] = {
        {"Green", {0, 255, 0}, {}, {}},
        {"Gray", {160, 160, 160}, {}, {}},
        {"Brown", {110, 60, 10}, {}, {}},
        {"Red", {255, 0, 0}, {}, {}},
        {"Light gray", {235, 235, 235}, {}, {}},
        {"Light brown", {190, 130, 60}, {}, {}},
        {"Light red", {255, 90, 90}, {}, {}},
        {"Light blue", {90, 180, 255}, {}, {}},
        {"Blue", {0, 0, 255}, {}, {}},
        {"Yellow", {255, 220, 0}, {}, {}},
        {"Beige", {230, 210, 150}, {}, {}},
        // teal, cyan and the like are missing because the palettes have nothing near them
        {"Orange", {255, 120, 0}, {255, 160, 90}, {190, 70, 0}},
        {"Gold", {215, 150, 30}, {255, 220, 80}, {80, 45, 0}},
        {"Lime", {150, 255, 90}, {180, 255, 90}, {25, 80, 5}},
        {"Olive", {110, 120, 60}, {160, 165, 100}, {35, 38, 15}},
        {"Purple", {190, 0, 190}, {255, 90, 255}, {70, 0, 66}},
        {"Pink", {255, 150, 170}, {255, 190, 190}, {110, 40, 45}},
        {"White", {255, 255, 255}, {255, 255, 255}, {110, 110, 110}},
        {"Black", {45, 45, 45}, {75, 75, 75}, {4, 4, 4}},
    };
    return c[i >= 0 && i < MAXSKINCOLORS ? i : 0];
}

#endif
