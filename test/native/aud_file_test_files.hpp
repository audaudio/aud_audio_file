// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// What the tests of the reader and the writer share: samples, files in a
// folder of the run and WAV files built byte by byte.

#ifndef AUD_FILE_TEST_FILES_HPP
#define AUD_FILE_TEST_FILES_HPP

#include <cstdint>
#include <string>
#include <vector>

#include "aud_audio_file.h"

namespace aud_test {

using Bytes = std::vector<uint8_t>;
using Channels = std::vector<std::vector<float>>;

// A path in the folder of this run, which is deleted at its end.
std::string pathOf(const std::string& name);

bool exists(const std::string& path);
Bytes readBytes(const std::string& path);
void writeBytes(const std::string& path, const Bytes& bytes);

// Noise on the grid of `bits`, full scale included, different per channel.
Channels noise(int channels, int64_t frames, int bits);

std::vector<const float*> pointersOf(const Channels& channels,
                                     int64_t offset = 0);

AudFileWriterConfig configOf(int channels, int bits,
                             int dither = AUD_FILE_DITHER_NONE);

// Writes `channels` in blocks of `block` frames; returns the first error.
int32_t writeFlac(const std::string& path, const Channels& channels, int bits,
                  int64_t block = 1000, int dither = AUD_FILE_DITHER_NONE);

// Reads a range; `result` is what aud_file_reader_read returned.
Channels readRange(AudFileReader* reader, int64_t start, int64_t frames,
                   int64_t* result);

// The whole file; empty when that fails.
Channels readAll(const std::string& path);

// The frames `start` to `start + frames` of `channels`.
Channels cut(const Channels& channels, int64_t start, int64_t frames);

struct Smpl {
  std::vector<AudFileLoop> loops;
};

// A WAV file of `data`, the raw bytes of the samples. `format` is 1 for PCM
// and 3 for float; `extensible` wraps it in WAVE_FORMAT_EXTENSIBLE.
Bytes wavOf(int format, int channels, int bits, const Bytes& data,
            const Smpl* smpl = nullptr, bool extensible = false);

}  // namespace aud_test

#endif  // AUD_FILE_TEST_FILES_HPP
