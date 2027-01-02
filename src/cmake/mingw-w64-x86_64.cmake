# CMake toolchain file for MinGW-w64 cross-compilation from Linux to Windows
# Usage: cmake .. -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

# Cross-compiler paths: use GCC MinGW (posix thread model for C++11 threads)
set(CMAKE_C_COMPILER   x86_64-w64-mingw32-gcc-posix)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++-posix)
set(CMAKE_RC_COMPILER  x86_64-w64-mingw32-windres)

# Deps staging area: the MINGW_DEPS environment variable, or ~/mingw-deps.
if(DEFINED ENV{MINGW_DEPS})
  set(MINGW_DEPS "$ENV{MINGW_DEPS}")
else()
  set(MINGW_DEPS "$ENV{HOME}/mingw-deps")
endif()

# Tell CMake's find_* commands to look in our deps staging area AND the MinGW sysroot.
# Deps staging area has SDL2, GLEW, PNG, JPEG, ZLIB, ENet copied from MSYS2.
set(CMAKE_FIND_ROOT_PATH "${MINGW_DEPS}" /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# Do NOT set CMAKE_SYSROOT here.  Setting it passes --sysroot to the compiler
# which disrupts the C++ stdlib's #include_next chain and breaks <ctime> /
# <chrono> when they try to pull clock_t / tm from the system time.h.
# The MinGW cross-compiler already knows its own sysroot path internally.

# Link flags: bundle libgcc/libstdc++ statically to avoid needing those DLLs.
# SDL2, SDL2_mixer and other MSYS2 libraries are linked via their DLL import
# libs (.dll.a) so the corresponding DLLs must be shipped alongside the exe.
set(CMAKE_C_FLAGS_INIT   "-Wno-missing-attributes -Wno-error")
set(CMAKE_CXX_FLAGS_INIT "-static-libgcc -static-libstdc++ -Wno-missing-attributes -Wno-error")

# No RPATH on Windows
set(CMAKE_SKIP_RPATH TRUE)

# pkg-config: point at our staging area's .pc files.
set(PKG_CONFIG_EXECUTABLE    /usr/bin/pkg-config)
set(ENV{PKG_CONFIG_PATH}     "${MINGW_DEPS}/lib/pkgconfig")
set(ENV{PKG_CONFIG_LIBDIR}   "${MINGW_DEPS}/lib/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "")
