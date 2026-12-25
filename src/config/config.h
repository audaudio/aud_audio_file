// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The configuration of the vendored libFLAC. Its own build writes this file
// with CMake for one target; a build hook has no configure step, so what
// CMake finds out is told from the macros of the compiler here. Only
// libFLAC includes it, through HAVE_CONFIG_H.

#ifndef AUD_LIBFLAC_CONFIG_H
#define AUD_LIBFLAC_CONFIG_H

#define PACKAGE_VERSION "1.5.0"

// Every target of the package is little endian.
#define CPU_IS_BIG_ENDIAN 0
#define WORDS_BIGENDIAN 0

// Native FLAC only, no Ogg; a stream is encoded on the thread that calls,
// so HAVE_PTHREAD stays undefined.
#define FLAC__HAS_OGG 0
#define OGG_FOUND 0

#define HAVE_LROUND 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1

#if !defined(_WIN32)
#define HAVE_FSEEKO 1
#endif

#if defined(__GNUC__) || defined(__clang__)
#define HAVE_BSWAP16 1
#define HAVE_BSWAP32 1
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
#define FLAC__CPU_ARM64 1
#define FLAC__HAS_NEONINTRIN 1
#define FLAC__HAS_A64NEONINTRIN 1
#else
#define FLAC__HAS_NEONINTRIN 0
#define FLAC__HAS_A64NEONINTRIN 0
#endif

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || \
    defined(_M_IX86)
#define FLAC__HAS_X86INTRIN 1
#define FLAC__ALIGN_MALLOC_DATA 1
#if !defined(_MSC_VER) || defined(__clang__)
// GCC and Clang compile the AVX functions through a target attribute and
// choose them at run time; MSVC would need a flag per file.
#define FLAC__USE_AVX 1
#define HAVE_CPUID_H 1
#endif
#else
#define FLAC__HAS_X86INTRIN 0
#endif

// 64-bit words where a register holds one.
#if defined(__LP64__) || defined(_WIN64)
#define ENABLE_64_BIT_WORDS 1
#else
#define ENABLE_64_BIT_WORDS 0
#endif

#endif  // AUD_LIBFLAC_CONFIG_H
