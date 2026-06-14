# QNX SDP cross-compile toolchain for CMake
# ─────────────────────────────────────────────────────────────────────────────
# Usage:
#   cmake -B build-qnx \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/qnx_toolchain.cmake \
#         -DCMAKE_BUILD_TYPE=Release
#
# Set QNX_HOST and QNX_TARGET in your shell environment, or override the
# defaults below.
# ─────────────────────────────────────────────────────────────────────────────

set(CMAKE_SYSTEM_NAME      QNX)
set(CMAKE_SYSTEM_PROCESSOR aarch64)   # change to x86_64 for x86 targets

# ── SDP paths ─────────────────────────────────────────────────────────────────
if(DEFINED ENV{QNX_HOST})
    set(QNX_HOST   "$ENV{QNX_HOST}")
else()
    set(QNX_HOST   "/opt/qnx800/host/linux/x86_64")
endif()

if(DEFINED ENV{QNX_TARGET})
    set(QNX_TARGET "$ENV{QNX_TARGET}")
else()
    set(QNX_TARGET "/opt/qnx800/target/qnx")
endif()

# ── Compilers ────────────────────────────────────────────────────────────────
set(CMAKE_C_COMPILER
    "${QNX_HOST}/usr/bin/aarch64-unknown-nto-qnx8.0.0-gcc")
set(CMAKE_CXX_COMPILER
    "${QNX_HOST}/usr/bin/aarch64-unknown-nto-qnx8.0.0-g++")

# ── Sysroot ───────────────────────────────────────────────────────────────────
set(CMAKE_SYSROOT              "${QNX_TARGET}")
set(CMAKE_FIND_ROOT_PATH       "${QNX_TARGET}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
