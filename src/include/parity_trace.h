// Opt-in, tic-windowed parity trace.
//
//   -tracedemo <start>:<end>   log events only while the map tic is inside this
//                              inclusive window (a bare <N> is that one tic)
//   -tracefile <file>          write the log here (default: stderr)
//   -tracemonsters             also log monster TryMove / SlideMove
//
// The same switches can be set with DL_TRACEDDEMO, DL_TRACEFILE and
// DL_TRACEMONSTERS. A command-line switch wins over the environment.
//
// parity_trace_hot is false for the whole run unless a window was requested,
// and false outside that window. Hot paths must test it before any formatting
// or caller lookup, so a disabled trace is one predicted branch.

#ifndef parity_trace_h
#define parity_trace_h 1

#include <cstdarg>
#include <cstdio>

extern bool parity_trace_hot;
extern bool parity_trace_armed;
extern bool parity_trace_monsters;

/// Parse "start:end" (inclusive) or a single tic. Returns false on junk or end < start.
bool ParityTrace_ParseWindow(const char *spec, int *lo, int *hi);

/// Read the command line / environment. Call once at startup. No-op when no window was given.
void ParityTrace_Init();

/// Arm a window onto an already-open stream. Used by Init and by tests.
void ParityTrace_Arm(int lo, int hi, FILE *out, bool monsters);

/// The map tic about to be simulated (the same number the headless dump will write).
void ParityTrace_BeginTic(unsigned tic);
void ParityTrace_EndTic();
unsigned ParityTrace_Tic();

/// One P_Random result. `index` is the table index after the step, `caller` its return address.
void ParityTrace_Random(unsigned index, unsigned value, void *caller);

/// One already-formatted event body (no newline). No-op unless the window is hot.
void ParityTrace_Write(const char *fmt, ...);

/// Drop a destroyed actor from the trace id table. No-op unless a window was armed.
void ParityTrace_Forget(const void *actor);

#if defined(__GNUC__)
#define PARITY_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define PARITY_UNLIKELY(x) (x)
#endif

#if defined(_MSC_VER)
#include <intrin.h>
#define PARITY_RETURN_ADDR() _ReturnAddress()
#elif defined(__GNUC__)
#define PARITY_RETURN_ADDR() __builtin_return_address(0)
#else
#define PARITY_RETURN_ADDR() ((void *)0)
#endif

#endif
