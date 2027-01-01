// -*- C++ -*-
// Bounds-checked wrappers for the C library calls Safe C++ leaves off its
// list (SCX0028) or treats as unchecked raw-pointer calls (SCX0030).
//
// Each wrapper checks the arguments it can see, then calls the C library so
// the result stays byte-identical to the call it replaces. DL_UNSAFE marks
// that libc boundary for the checker; it is not a substitute for the checks.
//
// C++11 has no std::span or std::string_view. Buffers are a pointer plus a
// length, or an array whose size is part of the type. Prefer the array
// overloads of snprintf so the destination size cannot drift from the buffer.
#pragma once

#include "safe/unsafe.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#if defined(_WIN32)
#include <string.h>
#else
#include <strings.h>
#endif

namespace safe
{

// Copy n bytes. n must fit both capacities. A zero count is a no-op and does
// not require non-null pointers, matching memcpy.
DL_UNSAFE inline void copy(void *dst, size_t dst_n, const void *src, size_t src_n, size_t n)
{
    if (n == 0)
        return;
    if (dst == 0 || src == 0 || n > dst_n || n > src_n)
        std::abort();
    std::memcpy(dst, src, n);
}

template <typename T, size_t Nd, typename U, size_t Ns>
inline void copy(T (&dst)[Nd], const U (&src)[Ns], size_t n)
{
    copy(static_cast<void *>(dst), Nd * sizeof(T), static_cast<const void *>(src), Ns * sizeof(U), n);
}

template <typename T, size_t Nd>
inline void copy(T (&dst)[Nd], const void *src, size_t src_n, size_t n)
{
    copy(static_cast<void *>(dst), Nd * sizeof(T), src, src_n, n);
}

template <typename U, size_t Ns>
inline void copy(void *dst, size_t dst_n, const U (&src)[Ns], size_t n)
{
    copy(dst, dst_n, static_cast<const void *>(src), Ns * sizeof(U), n);
}

// Same as copy, but overlapping ranges are allowed.
DL_UNSAFE inline void move(void *dst, size_t dst_n, const void *src, size_t src_n, size_t n)
{
    if (n == 0)
        return;
    if (dst == 0 || src == 0 || n > dst_n || n > src_n)
        std::abort();
    std::memmove(dst, src, n);
}

// Fill n bytes. n must fit the destination capacity.
DL_UNSAFE inline void fill(void *dst, size_t dst_n, int c, size_t n)
{
    if (n == 0)
        return;
    if (dst == 0 || n > dst_n)
        std::abort();
    std::memset(dst, c, n);
}

template <typename T, size_t N>
inline void fill(T (&dst)[N], int c, size_t n)
{
    fill(static_cast<void *>(dst), N * sizeof(T), c, n);
}

// Case-insensitive compare of two C strings. Null pointers abort. The result
// matches libc strcasecmp / _stricmp for the same non-null arguments.
DL_UNSAFE inline int strcasecmp(const char *a, const char *b)
{
    if (a == 0 || b == 0)
        std::abort();
#if defined(_WIN32)
    return _stricmp(a, b);
#else
    return ::strcasecmp(a, b);
#endif
}

// Compare at most n characters. Null pointers abort.
DL_UNSAFE inline int strncasecmp(const char *a, const char *b, size_t n)
{
    if (a == 0 || b == 0)
        std::abort();
#if defined(_WIN32)
    return _strnicmp(a, b, n);
#else
    return ::strncasecmp(a, b, n);
#endif
}

// Format into a buffer of n bytes. Same truncation and return value as libc
// snprintf: the number of characters that would have been written, or a
// negative value on error. n == 0 is allowed and writes nothing.
template <size_t F, typename... Args>
DL_UNSAFE inline int snprintf(char *buf, size_t n, const char (&fmt)[F], const Args &... args)
{
    if (n != 0 && buf == 0)
        std::abort();
    return ::snprintf(buf, n, fmt, args...);
}

// Destination size comes from the array type, so a later resize cannot leave
// a stale sizeof at the call site.
template <size_t N, size_t F, typename... Args>
DL_UNSAFE inline int snprintf(char (&buf)[N], const char (&fmt)[F], const Args &... args)
{
    return ::snprintf(buf, N, fmt, args...);
}

// A copy of a C string. A null pointer gives an empty one.
DL_UNSAFE inline std::string text(const char *s)
{
    return s ? std::string(s) : std::string();
}

} // namespace safe
