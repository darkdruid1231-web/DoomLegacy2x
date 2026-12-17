// Frame capture for 1.x image comparison.
//
//   -framedump FILE -frametic N
//
// Writes one PPM on the first clean level frame whose map tic is N, then quits.
// Software reads the palette framebuffer. OpenGL reads the back buffer with
// glReadPixels just before the swap (bottom-up, stored right-side up). Absent the
// flag, the only cost is a cached false check: no readback, no allocation.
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
/// Software writes the PPM here. OpenGL only arms the capture; the present reads
/// the back buffer and writes it.
void FrameDump_AfterFrame(bool level);

/// True only after AfterFrame armed an OpenGL capture for this frame.
bool FrameDump_ConsumeGL(unsigned *tic);

/// bottom_up is glReadPixels order (row 0 is the bottom). NULL fails the capture.
/// Writes the PPM right-side up and exits.
void FrameDump_CommitGL(const unsigned char *bottom_up, int w, int h, unsigned tic);

#endif
