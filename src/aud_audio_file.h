// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The C API of aud_audio_file: a reader of FLAC and WAV files and a writer
// of FLAC files. Samples are 32-bit float in -1 to 1, one buffer per
// channel. Every function returns a code of aud_abi.h. A reader or a writer
// is used by one thread at a time, which may change from call to call; two
// of them share nothing.

#ifndef AUD_AUDIO_FILE_H
#define AUD_AUDIO_FILE_H

#include <stdint.h>

#include "aud_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

// ............................................................................
// What a file holds

// The formats of a file.
enum {
  AUD_FILE_FORMAT_FLAC = 0,
  AUD_FILE_FORMAT_WAV = 1,
};

// The loops an AudFileInfo has room for; further ones are left out.
#define AUD_FILE_MAX_LOOPS 8

// A loop of the chunk `smpl` of a WAV file.
typedef struct AudFileLoop {
  // The first frame of the loop.
  uint32_t start;
  // The last frame of the loop, which is played too.
  uint32_t end;
  // How often it is played; 0 is for ever.
  uint32_t count;
} AudFileLoop;

typedef struct AudFileInfo {
  // The size of the struct the caller knows.
  uint32_t struct_size;
  // One of AUD_FILE_FORMAT_*.
  int32_t format;
  // The frames per channel.
  int64_t frames;
  // The sample rate in Hz.
  double sample_rate;
  int32_t channels;
  // The bits of a sample in the file.
  int32_t bits_per_sample;
  // 1 when the samples of the file are float, 0 when they are integers.
  int32_t is_float;
  // The entries of `loops`.
  int32_t num_loops;
  AudFileLoop loops[AUD_FILE_MAX_LOOPS];
} AudFileInfo;

// ............................................................................
// Reading

typedef struct AudFileReader AudFileReader;

// Opens the FLAC or WAV file at the UTF-8 `path`; its first bytes tell the
// format, not its name. Returns NULL and the code in `result` when that
// fails: AUD_ERROR_NOT_FOUND without the file, AUD_ERROR_FORMAT for a file
// that is neither or whose header is damaged, AUD_ERROR_UNSUPPORTED for a
// WAV file that is not PCM of 16, 24 or 32 bit or float of 32 bit.
//
// The header is enough to open a file, with one exception: a FLAC stream
// that does not state its length is decoded once to count its frames.
AUD_EXPORT AudFileReader* aud_file_reader_open(const char* path,
                                               int32_t* result);

// Fills `info`, whose struct_size the caller set.
AUD_EXPORT int32_t aud_file_reader_info(const AudFileReader* reader,
                                        AudFileInfo* info);

// Reads up to `frames` frames from frame `start` on into `channels`, one
// buffer for each channel of the file. Returns the frames read, which are
// fewer only at the end of the file, or a code: AUD_ERROR_FORMAT when the
// file is damaged or cut off in the range. Allocates nothing.
AUD_EXPORT int64_t aud_file_reader_read(AudFileReader* reader, int64_t start,
                                        int64_t frames,
                                        float* const* channels);

// Closes the file and frees the reader; NULL is fine.
AUD_EXPORT void aud_file_reader_close(AudFileReader* reader);

// ............................................................................
// Writing

// The dither of the writer.
enum {
  AUD_FILE_DITHER_NONE = 0,
  // Noise of a triangular distribution, two steps of the bit depth wide.
  // Its generator starts equal in each writer, so the same samples give the
  // same file.
  AUD_FILE_DITHER_TRIANGULAR = 1,
};

typedef struct AudFileWriterConfig {
  // The size of the struct the caller knows.
  uint32_t struct_size;
  // 1 to 8.
  int32_t channels;
  // In Hz, a whole number from 1 to 1048575.
  double sample_rate;
  // 16 or 24.
  int32_t bits_per_sample;
  // One of AUD_FILE_DITHER_*.
  int32_t dither;
  // 0, the fastest, to 8, the smallest file.
  int32_t compression;
} AudFileWriterConfig;

typedef struct AudFileWriter AudFileWriter;

// Creates a FLAC file at the UTF-8 `path`; an existing file is replaced.
// Returns NULL and the code in `result` when that fails:
// AUD_ERROR_INVALID_ARGUMENT for a config out of range, which leaves an
// existing file alone, AUD_ERROR_NOT_FOUND without the folder,
// AUD_ERROR_FAILED when the system refuses the file.
AUD_EXPORT AudFileWriter* aud_file_writer_create(
    const char* path, const AudFileWriterConfig* config, int32_t* result);

// Appends `frames` frames, one buffer for each channel. Values outside of
// -1 to 1 are clamped, NaN is silence. Allocates nothing. After
// AUD_ERROR_FAILED, e.g. on a full disk, only finish and abort are left.
AUD_EXPORT int32_t aud_file_writer_write(AudFileWriter* writer,
                                         const float* const* channels,
                                         int64_t frames);

// Encodes what is left, writes the length and the checksum into the header,
// closes the file and frees the writer, also when it returns an error; the
// file stays then with what it holds. `frames`, which may be NULL, is set to
// the frames of the file.
AUD_EXPORT int32_t aud_file_writer_finish(AudFileWriter* writer,
                                          int64_t* frames);

// Closes the file, deletes it and frees the writer; NULL is fine.
AUD_EXPORT void aud_file_writer_abort(AudFileWriter* writer);

#ifdef __cplusplus
}
#endif

#endif  // AUD_AUDIO_FILE_H
