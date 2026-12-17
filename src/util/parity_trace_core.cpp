// Tic-window gate and the trace log. No command-line or engine types.

#include "parity_trace.h"

#include <cstdlib>
#include <cstring>

#if defined(__GNUC__) && !defined(_WIN32)
#include <cxxabi.h>
#include <dlfcn.h>
#endif

bool parity_trace_hot = false;
bool parity_trace_armed = false;
bool parity_trace_monsters = false;

static int win_lo = 0;
static int win_hi = -1;
static unsigned current_tic = 0;
static FILE *out = NULL;

bool ParityTrace_ParseWindow(const char *spec, int *lo, int *hi)
{
    if (!spec || !lo || !hi || !spec[0])
        return false;

    // A single tic, or start:end. Both ends are inclusive. No sign, no junk.
    const char *colon = strchr(spec, ':');
    char *end = NULL;
    long a = strtol(spec, &end, 10);
    if (end == spec || a < 0 || a > 1000000000L)
        return false;
    if (!colon)
    {
        if (*end != '\0')
            return false;
        *lo = (int)a;
        *hi = (int)a;
        return true;
    }
    if (end != colon)
        return false;
    long b = strtol(colon + 1, &end, 10);
    if (end == colon + 1 || *end != '\0' || b < a || b > 1000000000L)
        return false;
    *lo = (int)a;
    *hi = (int)b;
    return true;
}

void ParityTrace_Arm(int lo, int hi, FILE *stream, bool monsters)
{
    win_lo = lo;
    win_hi = hi;
    out = stream;
    parity_trace_monsters = monsters;
    parity_trace_armed = stream != NULL && hi >= lo;
    parity_trace_hot = false;
}

void ParityTrace_BeginTic(unsigned tic)
{
    current_tic = tic;
    parity_trace_hot = parity_trace_armed && (int)tic >= win_lo && (int)tic <= win_hi;
}

void ParityTrace_EndTic()
{
    parity_trace_hot = false;
}

unsigned ParityTrace_Tic()
{
    return current_tic;
}

static void Site(void *ra, char *buf, size_t n)
{
    if (!ra)
    {
        snprintf(buf, n, "?");
        return;
    }
#if defined(__GNUC__) && !defined(_WIN32)
    Dl_info info;
    if (dladdr(ra, &info) && info.dli_sname && info.dli_saddr)
    {
        const char *name = info.dli_sname;
        int status = 0;
        char *dem = abi::__cxa_demangle(info.dli_sname, NULL, NULL, &status);
        if (status == 0 && dem)
            name = dem;
        else
        {
            free(dem);
            dem = NULL;
        }
        unsigned long long off = (unsigned long long)((char *)ra - (char *)info.dli_saddr);
        snprintf(buf, n, "%s+0x%llx", name, off);
        free(dem);
        return;
    }
    if (dladdr(ra, &info) && info.dli_fbase)
    {
        unsigned long long off = (unsigned long long)((char *)ra - (char *)info.dli_fbase);
        snprintf(buf, n, "+0x%llx", off);
        return;
    }
#endif
    // Offset from a function in this image: stable across ASLR for one binary.
    static int anchor = 0;
    unsigned long long off = (unsigned long long)((char *)ra - (char *)&anchor);
    snprintf(buf, n, "+0x%llx", off);
}

void ParityTrace_Random(unsigned index, unsigned value, void *caller)
{
    if (!parity_trace_hot || !out)
        return;
    char site[192];
    Site(caller, site, sizeof site);
    fprintf(out, "RNG %u %u %u %s\n", current_tic, index, value, site);
    fflush(out);
}

void ParityTrace_Write(const char *fmt, ...)
{
    if (!parity_trace_hot || !out || !fmt)
        return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
    fflush(out);
}
