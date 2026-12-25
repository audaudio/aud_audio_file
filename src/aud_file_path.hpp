// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// Files by UTF-8 paths on every platform.

#ifndef AUD_FILE_PATH_HPP
#define AUD_FILE_PATH_HPP

#include <cstdint>
#include <cstdio>
#include <string>

namespace aud_file {

// Opens `path` like fopen; returns null and an AUD_ERROR_* in `result` when
// that fails.
std::FILE* open(const std::string& path, const char* mode, int32_t* result);

// Moves in files of more than 2 GB too; false when that fails.
bool seek(std::FILE* file, int64_t offset, int origin);

// The position, -1 when it is unknown.
int64_t tell(std::FILE* file);

// Deletes the file.
void remove(const std::string& path);

}  // namespace aud_file

#endif  // AUD_FILE_PATH_HPP
