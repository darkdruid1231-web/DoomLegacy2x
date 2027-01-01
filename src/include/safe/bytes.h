// -*- C++ -*-
// Bounds-checked loads and stores for raw byte buffers.
//
// Safe C++ rejects indexing a raw pointer (SCX0036) and pointer walking
// (SCX0055). These helpers check the index against the buffer length, then
// touch the one byte. DL_UNSAFE marks that raw-pointer boundary; it is not a
// substitute for the checks. A bad index or a null pointer aborts.
#pragma once

#include "safe/unsafe.h"

#include <stddef.h>
#include <stdint.h>

#include <cstdlib>

namespace safe
{

DL_UNSAFE inline uint8_t load_u8(const uint8_t *p, size_t n, size_t i)
{
    if (p == 0 || i >= n)
        std::abort();
    return p[i];
}

DL_UNSAFE inline void store_u8(uint8_t *p, size_t n, size_t i, uint8_t v)
{
    if (p == 0 || i >= n)
        std::abort();
    p[i] = v;
}

DL_UNSAFE inline int32_t load_i32(const int32_t *p, size_t n, size_t i)
{
    if (p == 0 || i >= n)
        std::abort();
    return p[i];
}

DL_UNSAFE inline uint8_t load_bytes(const void *p, size_t n, size_t i)
{
    return load_u8(static_cast<const uint8_t *>(p), n, i);
}

DL_UNSAFE inline bool load_flag(const bool *p, size_t n, size_t i)
{
    if (p == 0 || i >= n)
        std::abort();
    return p[i];
}

DL_UNSAFE inline void store_flag(bool *p, size_t n, size_t i, bool v)
{
    if (p == 0 || i >= n)
        std::abort();
    p[i] = v;
}

/// The item i of an array of n.
template <typename T>
DL_UNSAFE inline const T *item(const T *p DL_BORROWED, size_t n, size_t i)
{
    if (p == 0 || i >= n)
        std::abort();
    return p + i;
}

} // namespace safe
