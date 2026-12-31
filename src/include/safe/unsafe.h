// -*- C++ -*-
// Safe C++ marks a vouched function __unsafe. GCC and Clang do not know that
// keyword, so the production build sees an empty macro.
#pragma once

#if defined(__SAFE_CXX__)
#define DL_UNSAFE __unsafe
#else
#define DL_UNSAFE
#endif
