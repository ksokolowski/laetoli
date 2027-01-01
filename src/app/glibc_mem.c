/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Krzysztof Sokołowski */
/* zig cross builds only (CMakeLists.txt), after Olduvai's src/app/glibc_mem.c. zig links its compiler runtime as one object whenever
   the program needs a helper from it, and that object's weak memset/memcpy/memmove/memcmp/bcmp then win over glibc's at link time:
   copies a word or less at a time, compares a byte. These strong definitions call glibc's own, which a handheld's system may route
   to an optimised library (ROCKNIX's libarmmem), bound by symbol version: a versioned reference can't resolve to the runtime's
   unversioned copies. Built with -fno-builtin, so the compiler doesn't turn a body back into a call to the function it defines. */
#include <stddef.h>

#if defined(__aarch64__)
#define LAETOLI_GLIBC_BASE "GLIBC_2.17"
#elif defined(__arm__)
#define LAETOLI_GLIBC_BASE "GLIBC_2.4"
#else
#error "glibc_mem.c: add this architecture's glibc base version"
#endif

void* laetoli_glibc_memset(void* d, int c, size_t n);
void* laetoli_glibc_memcpy(void* d, const void* s, size_t n);
void* laetoli_glibc_memmove(void* d, const void* s, size_t n);
int laetoli_glibc_memcmp(const void* a, const void* b, size_t n);
int laetoli_glibc_bcmp(const void* a, const void* b, size_t n);
__asm__(".symver laetoli_glibc_memset, memset@" LAETOLI_GLIBC_BASE);
__asm__(".symver laetoli_glibc_memcpy, memcpy@" LAETOLI_GLIBC_BASE);
__asm__(".symver laetoli_glibc_memmove, memmove@" LAETOLI_GLIBC_BASE);
__asm__(".symver laetoli_glibc_memcmp, memcmp@" LAETOLI_GLIBC_BASE);
__asm__(".symver laetoli_glibc_bcmp, bcmp@" LAETOLI_GLIBC_BASE);

/* Hidden: our own code links to these, but they must never be exported. An exported memset lets the dynamic loader bind the
   versioned call above back to this very function (Olduvai's aarch64 LTO build hung so, a jump to itself). */
#define LAETOLI_HIDDEN __attribute__((visibility("hidden")))
LAETOLI_HIDDEN void* memset(void* d, int c, size_t n) { return laetoli_glibc_memset(d, c, n); }
LAETOLI_HIDDEN void* memcpy(void* d, const void* s, size_t n) { return laetoli_glibc_memcpy(d, s, n); }
LAETOLI_HIDDEN void* memmove(void* d, const void* s, size_t n) { return laetoli_glibc_memmove(d, s, n); }
LAETOLI_HIDDEN int memcmp(const void* a, const void* b, size_t n) { return laetoli_glibc_memcmp(a, b, n); }
LAETOLI_HIDDEN int bcmp(const void* a, const void* b, size_t n) { return laetoli_glibc_bcmp(a, b, n); }
