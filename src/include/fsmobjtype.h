// FraggleScript mobj type numbers.
// Scripts in existing WADs use 1x's mobjtype numbering (1x info.h:3022). 2x inserts the
// MT_LEGACY placeholder (the default thing) after MT_DOOM_END, so every Legacy type from
// MT_CHASECAM up is one higher than in 1x. Translate at the script boundary.
//
// 1x had no Heretic or Hexen support, so only Doom-family games translate; Heretic/Hexen scripts
// use 2x's numbering directly (the caller skips the translation there).
#ifndef FSMOBJTYPE_H
#define FSMOBJTYPE_H

namespace fsmobjtype
{

/// 1x MT_CHASECAM: the first type that moved.
const int FIRST_SHIFTED = 137;
/// 1x MT_NODE: the last Legacy type of the shifted block.
const int LAST_SHIFTED = 147;

/// Script (1x) type number -> engine mobjtype_t value.
inline int ToEngine(int fs)
{
    if (fs >= FIRST_SHIFTED && fs <= LAST_SHIFTED)
        return fs + 1;
    return fs;
}

/// Engine mobjtype_t value -> script (1x) type number, or -1 when 1x has no such type.
inline int ToScript(int engine)
{
    if (engine == FIRST_SHIFTED)
        return -1; // MT_LEGACY, the placeholder only 2x has
    if (engine > FIRST_SHIFTED && engine <= LAST_SHIFTED + 1)
        return engine - 1;
    return engine;
}

} // namespace fsmobjtype

#endif
