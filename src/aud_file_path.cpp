// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// fseeko with 64 bits on 32-bit Android.
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif

#include "aud_file_path.hpp"

#include <cerrno>

#include "aud_abi.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/types.h>
#endif

namespace aud_file {

#if defined(_WIN32)
static std::wstring wide(const std::string& text) {
  const int length =
      MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
  if (length <= 0) return std::wstring();
  std::wstring result(static_cast<size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &result[0], length);
  return result;
}
#endif

std::FILE* open(const std::string& path, const char* mode, int32_t* result) {
  errno = 0;
#if defined(_WIN32)
  std::FILE* file = _wfopen(wide(path).c_str(), wide(mode).c_str());
#else
  std::FILE* file = std::fopen(path.c_str(), mode);
#endif
  if (file != nullptr) {
    *result = AUD_OK;
  } else {
    *result = errno == ENOENT || errno == ENOTDIR ? AUD_ERROR_NOT_FOUND
                                                  : AUD_ERROR_FAILED;
  }
  return file;
}

bool seek(std::FILE* file, int64_t offset, int origin) {
#if defined(_WIN32)
  return _fseeki64(file, offset, origin) == 0;
#else
  return fseeko(file, static_cast<off_t>(offset), origin) == 0;
#endif
}

int64_t tell(std::FILE* file) {
#if defined(_WIN32)
  return _ftelli64(file);
#else
  return static_cast<int64_t>(ftello(file));
#endif
}

void remove(const std::string& path) {
#if defined(_WIN32)
  _wremove(wide(path).c_str());
#else
  std::remove(path.c_str());
#endif
}

}  // namespace aud_file
