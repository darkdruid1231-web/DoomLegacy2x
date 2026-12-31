// -*- C++ -*-
// Checked wrappers for C library calls that Safe C++ leaves off its list
// (SCX0028) or treats as unchecked raw-pointer calls (SCX0030).
//
// Each wrapper is DL_UNSAFE: the body may call the C function, and callers
// are still checked. Results match the C library for the same arguments.
#pragma once

#include "safe/unsafe.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <string.h>
#else
#include <strings.h>
#endif

namespace safe
{

#if defined(_WIN32)
DL_UNSAFE inline int strcasecmp(const char *a, const char *b)
{
    return _stricmp(a, b);
}

DL_UNSAFE inline int strncasecmp(const char *a, const char *b, size_t n)
{
    return _strnicmp(a, b, n);
}
#else
DL_UNSAFE inline int strcasecmp(const char *a, const char *b)
{
    return ::strcasecmp(a, b);
}

DL_UNSAFE inline int strncasecmp(const char *a, const char *b, size_t n)
{
    return ::strncasecmp(a, b, n);
}
#endif

// Return values are discarded: an __unsafe function that returns a pointer
// must say what that pointer borrows, and these call sites do not use it.
DL_UNSAFE inline void memcpy(void *dst, const void *src, size_t n)
{
    ::memcpy(dst, src, n);
}

DL_UNSAFE inline void memmove(void *dst, const void *src, size_t n)
{
    ::memmove(dst, src, n);
}

DL_UNSAFE inline void memset(void *dst, int c, size_t n)
{
    ::memset(dst, c, n);
}

// Same truncation and return value as the C library: the number of characters
// that would have been written, or a negative value on error.
// The format is a string literal so the checker can see the conversions.
template <size_t N, typename... Args>
DL_UNSAFE inline int snprintf(char *buf, size_t n, const char (&fmt)[N], Args... args)
{
    return ::snprintf(buf, n, fmt, args...);
}

} // namespace safe
