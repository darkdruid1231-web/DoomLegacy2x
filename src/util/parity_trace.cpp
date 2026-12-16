// Command line / environment for the parity trace. See include/parity_trace.h.

#include "parity_trace.h"

#include <cstdlib>

#include "m_argv.h"

void ParityTrace_Init()
{
    static bool once = false;
    if (once)
        return;
    once = true;

    const char *spec = NULL;
    if (M_CheckParm("-tracedemo") && M_IsNextParm())
        spec = M_GetNextParm();
    else
        spec = getenv("DL_TRACEDDEMO");
    if (!spec || !spec[0])
        return;

    int lo = 0, hi = 0;
    if (!ParityTrace_ParseWindow(spec, &lo, &hi))
    {
        fprintf(stderr, "parity-trace: bad window '%s' (want start:end)\n", spec);
        return;
    }

    bool monsters = M_CheckParm("-tracemonsters") != 0;
    if (!monsters)
    {
        const char *e = getenv("DL_TRACEMONSTERS");
        monsters = e && e[0] && e[0] != '0';
    }

    const char *path = NULL;
    if (M_CheckParm("-tracefile") && M_IsNextParm())
        path = M_GetNextParm();
    else
        path = getenv("DL_TRACEFILE");

    FILE *f = NULL;
    if (path && path[0])
    {
        f = fopen(path, "w");
        if (!f)
        {
            fprintf(stderr, "parity-trace: cannot open %s\n", path);
            return;
        }
    }
    else
        f = stderr;

    ParityTrace_Arm(lo, hi, f, monsters);
    fprintf(f, "# parity-trace %d:%d monsters=%d\n", lo, hi, monsters ? 1 : 0);
    fflush(f);
    // stderr is redirected to stderr.txt a few lines after SD_Init. Say it here,
    // on the real stderr, as well as in the log.
    if (f != stderr)
        fprintf(stderr, "parity-trace %d:%d monsters=%d\n", lo, hi, monsters ? 1 : 0);
}
