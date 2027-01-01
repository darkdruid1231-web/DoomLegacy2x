// -*- C++ -*-
// Safe C++ marks a vouched function __unsafe. GCC and Clang do not know that
// keyword, so the production build sees an empty macro.
//
// DL_UNSAFE is only the C-library / C-string boundary. The wrappers that use
// it still check pointers and sizes before they call libc.
#pragma once

#if defined(__SAFE_CXX__)
#define DL_UNSAFE __unsafe
#define DL_BORROWED [[clang::lifetimebound]] ///< what is returned lives in this parameter
#else
#define DL_UNSAFE
#define DL_BORROWED
#endif
