// Software frame capture for 1.x image comparison.
//
//   -framedump FILE -frametic N
//
// Writes one PPM of the software framebuffer on the first clean level frame whose
// map tic is N, then quits. Absent the flag, the only cost is a cached false check.
// While the flag is set, the game loop runs one tic per displayed frame and the
// clock does not sleep, so a short tic finishes in the time it takes to render it.

#ifndef FRAME_DUMP_H
#define FRAME_DUMP_H

#include <string.h>

#include "m_argv.h"

inline bool FrameDump_Active()
{
    static int on = -1;
    if (on < 0)
    {
        on = 0;
        for (int i = 1; i < myargc; i++)
        {
            if (myargv[i] && !strcasecmp(myargv[i], "-framedump"))
            {
                on = 1;
                break;
            }
        }
    }
    return on == 1;
}

inline bool FrameDump_FastClock()
{
    return FrameDump_Active();
}

/// Call on a finished frame (screen wipe already over). level is true in GS_LEVEL.
void FrameDump_AfterFrame(bool level);

#endif
