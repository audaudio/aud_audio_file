// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "FLAC/stream_encoder.h"
#include "aud_audio_file.h"
#include "aud_file_path.hpp"

namespace {

// The frames converted and encoded at once.
constexpr int64_t kScratchFrames = 4096;

constexpr double kMaxSampleRate = 1048575;

// ............................................................................
// The encoder writes through these; `user` is the FILE

FLAC__StreamEncoderWriteStatus writeFile(const FLAC__StreamEncoder*,
                                         const FLAC__byte* buffer,
                                         size_t bytes, uint32_t, uint32_t,
                                         void* user) {
  return std::fwrite(buffer, 1, bytes, static_cast<std::FILE*>(user)) == bytes
             ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK
             : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

FLAC__StreamEncoderSeekStatus seekFile(const FLAC__StreamEncoder*,
                                       FLAC__uint64 offset, void* user) {
  return aud_file::seek(static_cast<std::FILE*>(user),
                        static_cast<int64_t>(offset), SEEK_SET)
             ? FLAC__STREAM_ENCODER_SEEK_STATUS_OK
             : FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
}

FLAC__StreamEncoderTellStatus tellFile(const FLAC__StreamEncoder*,
                                       FLAC__uint64* offset, void* user) {
  const int64_t position = aud_file::tell(static_cast<std::FILE*>(user));
  if (position < 0) return FLAC__STREAM_ENCODER_TELL_STATUS_ERROR;
  *offset = static_cast<FLAC__uint64>(position);
  return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
}

bool isValid(const AudFileWriterConfig& config) {
  return config.struct_size >= sizeof(AudFileWriterConfig) &&
         config.channels >= 1 && config.channels <= 8 &&
         config.sample_rate >= 1 && config.sample_rate <= kMaxSampleRate &&
         config.sample_rate == std::floor(config.sample_rate) &&
         (config.bits_per_sample == 16 || config.bits_per_sample == 24) &&
         (config.dither == AUD_FILE_DITHER_NONE ||
          config.dither == AUD_FILE_DITHER_TRIANGULAR) &&
         config.compression >= 0 && config.compression <= 8;
}

}  // namespace

// ############################################################################
struct AudFileWriter {
  ~AudFileWriter() {
    if (encoder != nullptr) FLAC__stream_encoder_delete(encoder);
    if (file != nullptr) std::fclose(file);
  }

  int32_t create(const char* target, const AudFileWriterConfig& settings);
  double random();
  FLAC__int32 quantize(float sample);

  std::string path;
  AudFileWriterConfig config{};
  std::FILE* file = nullptr;
  FLAC__StreamEncoder* encoder = nullptr;
  bool failed = false;
  int64_t frames = 0;
  // Full scale: 2 to the power of the bits less one.
  double scale = 0;
  // The state of the xorshift generator; the seed is any number but 0.
  uint32_t noise = 0x9E3779B9u;
  // Interleaved samples of kScratchFrames frames.
  std::vector<FLAC__int32> scratch;
};

// ............................................................................
int32_t AudFileWriter::create(const char* target,
                              const AudFileWriterConfig& settings) {
  path = target;
  config = settings;
  scale = std::ldexp(1.0, config.bits_per_sample - 1);
  scratch.resize(static_cast<size_t>(kScratchFrames * config.channels));
  encoder = FLAC__stream_encoder_new();
  if (encoder == nullptr) return AUD_ERROR_OUT_OF_MEMORY;
  FLAC__stream_encoder_set_channels(encoder, config.channels);
  FLAC__stream_encoder_set_bits_per_sample(encoder, config.bits_per_sample);
  FLAC__stream_encoder_set_sample_rate(
      encoder, static_cast<uint32_t>(config.sample_rate));
  FLAC__stream_encoder_set_compression_level(encoder, config.compression);
  // The streamable subset leaves out sample rates such as 96001 Hz.
  FLAC__stream_encoder_set_streamable_subset(encoder, false);

  int32_t result = AUD_OK;
  file = aud_file::open(path, "w+b", &result);
  if (file == nullptr) return result;
  if (FLAC__stream_encoder_init_stream(encoder, writeFile, seekFile, tellFile,
                                       nullptr, file) !=
      FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
    std::fclose(file);
    file = nullptr;
    aud_file::remove(path);
    return AUD_ERROR_FAILED;
  }
  return AUD_OK;
}

// A number from -0.5 to 0.5, equally distributed.
double AudFileWriter::random() {
  noise ^= noise << 13;
  noise ^= noise >> 17;
  noise ^= noise << 5;
  return noise / 4294967296.0 - 0.5;
}

FLAC__int32 AudFileWriter::quantize(float sample) {
  double value = std::isnan(sample) ? 0.0 : sample * scale;
  if (config.dither == AUD_FILE_DITHER_TRIANGULAR) {
    value += random();
    value += random();
  }
  value = std::min(std::max(value, -scale), scale - 1);
  return static_cast<FLAC__int32>(std::lrint(value));
}

// ############################################################################
AudFileWriter* aud_file_writer_create(const char* path,
                                      const AudFileWriterConfig* config,
                                      int32_t* result) {
  int32_t ignored = AUD_OK;
  if (result == nullptr) result = &ignored;
  if (path == nullptr || config == nullptr || !isValid(*config)) {
    *result = AUD_ERROR_INVALID_ARGUMENT;
    return nullptr;
  }
  std::unique_ptr<AudFileWriter> writer(new (std::nothrow) AudFileWriter());
  if (writer == nullptr) {
    *result = AUD_ERROR_OUT_OF_MEMORY;
    return nullptr;
  }
  *result = writer->create(path, *config);
  return *result == AUD_OK ? writer.release() : nullptr;
}

int32_t aud_file_writer_write(AudFileWriter* writer,
                              const float* const* channels, int64_t frames) {
  if (writer == nullptr || channels == nullptr || frames < 0) {
    return AUD_ERROR_INVALID_ARGUMENT;
  }
  if (writer->failed) return AUD_ERROR_FAILED;
  const int32_t numChannels = writer->config.channels;
  int64_t done = 0;
  while (done < frames) {
    const int64_t block = std::min(kScratchFrames, frames - done);
    FLAC__int32* target = writer->scratch.data();
    for (int64_t i = 0; i < block; i += 1) {
      for (int32_t c = 0; c < numChannels; c += 1) {
        *target++ = writer->quantize(channels[c][done + i]);
      }
    }
    if (!FLAC__stream_encoder_process_interleaved(
            writer->encoder, writer->scratch.data(),
            static_cast<uint32_t>(block))) {
      writer->failed = true;
      return AUD_ERROR_FAILED;
    }
    done += block;
    writer->frames += block;
  }
  return AUD_OK;
}

int32_t aud_file_writer_finish(AudFileWriter* writer, int64_t* frames) {
  if (writer == nullptr) return AUD_ERROR_INVALID_ARGUMENT;
  std::unique_ptr<AudFileWriter> owner(writer);
  if (frames != nullptr) *frames = writer->frames;
  const bool encoded = FLAC__stream_encoder_finish(writer->encoder);
  // Closing writes the last bytes, which a full disk refuses.
  const bool closed = std::fclose(writer->file) == 0;
  writer->file = nullptr;
  return encoded && closed && !writer->failed ? AUD_OK : AUD_ERROR_FAILED;
}

void aud_file_writer_abort(AudFileWriter* writer) {
  if (writer == nullptr) return;
  const std::string path = writer->path;
  delete writer;
  aud_file::remove(path);
}
