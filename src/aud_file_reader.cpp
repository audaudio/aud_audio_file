// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

#include "aud_audio_file.h"
#include "aud_file_path.hpp"

// The decoders of dr_libs are compiled into this unit and seen nowhere else:
// a plugin links all packages into one library, and another one may bring
// dr_libs, too. Files are opened by aud_file_path.cpp, so they need no stdio
// of their own.
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define DRFLAC_API static
#define DRFLAC_PRIVATE static
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "third_party/dr_libs/dr_flac.h"
#define DRWAV_API static
#define DRWAV_PRIVATE static
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "third_party/dr_libs/dr_wav.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace {

// The frames decoded at once, between the file and the buffers of the
// caller.
constexpr int64_t kScratchFrames = 4096;

// ............................................................................
// The decoders read through these; `user` is the FILE

size_t readFile(void* user, void* buffer, size_t bytes) {
  return std::fread(buffer, 1, bytes, static_cast<std::FILE*>(user));
}

drflac_bool32 seekFlac(void* user, int offset, drflac_seek_origin origin) {
  return aud_file::seek(
      static_cast<std::FILE*>(user), offset,
      origin == drflac_seek_origin_start ? SEEK_SET : SEEK_CUR);
}

drwav_bool32 seekWav(void* user, int offset, drwav_seek_origin origin) {
  return aud_file::seek(static_cast<std::FILE*>(user), offset,
                        origin == drwav_seek_origin_start ? SEEK_SET
                                                          : SEEK_CUR);
}

}  // namespace

// ############################################################################
struct AudFileReader {
  ~AudFileReader() {
    if (flac != nullptr) drflac_close(flac);
    if (hasWav) drwav_uninit(&wav);
    if (file != nullptr) std::fclose(file);
  }

  int32_t open(const char* path);
  int32_t openFlac();
  int32_t openWav();
  void readLoops();
  bool seekTo(int64_t frame);
  int64_t decode(int64_t frames);
  bool flacIsInPlace() const;

  std::FILE* file = nullptr;
  drflac* flac = nullptr;
  drwav wav{};
  bool hasWav = false;
  AudFileInfo info{};
  // The frame the decoder gives next, -1 when that is unknown.
  int64_t position = 0;
  // Interleaved samples of kScratchFrames frames.
  std::vector<float> scratch;
};

// ............................................................................
int32_t AudFileReader::open(const char* path) {
  int32_t result = AUD_OK;
  file = aud_file::open(path, "rb", &result);
  if (file == nullptr) return result;

  char magic[4] = {};
  const size_t bytes = std::fread(magic, 1, sizeof(magic), file);
  // A folder opens on some systems and fails here.
  if (std::ferror(file)) return AUD_ERROR_FAILED;
  if (bytes != sizeof(magic)) return AUD_ERROR_FORMAT;
  if (!aud_file::seek(file, 0, SEEK_SET)) return AUD_ERROR_FAILED;

  info.struct_size = sizeof(AudFileInfo);
  if (std::memcmp(magic, "fLaC", 4) == 0) {
    result = openFlac();
  } else if (std::memcmp(magic, "RIFF", 4) == 0 ||
             std::memcmp(magic, "RF64", 4) == 0) {
    result = openWav();
  } else {
    result = AUD_ERROR_FORMAT;
  }
  if (result == AUD_OK) {
    scratch.resize(static_cast<size_t>(kScratchFrames * info.channels));
  }
  return result;
}

int32_t AudFileReader::openFlac() {
  flac = drflac_open(readFile, seekFlac, file, nullptr);
  if (flac == nullptr) return AUD_ERROR_FORMAT;
  info.format = AUD_FILE_FORMAT_FLAC;
  info.sample_rate = flac->sampleRate;
  info.channels = flac->channels;
  info.bits_per_sample = flac->bitsPerSample;
  info.frames = static_cast<int64_t>(flac->totalPCMFrameCount);
  if (info.frames == 0) {
    // A stream encoded without a way back to its header.
    info.frames = static_cast<int64_t>(
        drflac_read_pcm_frames_s32(flac, UINT64_MAX, nullptr));
    // Seeking stops at the length the decoder knows.
    flac->totalPCMFrameCount = static_cast<uint64_t>(info.frames);
    position = -1;
  }
  return AUD_OK;
}

int32_t AudFileReader::openWav() {
  if (!drwav_init_with_metadata(&wav, readFile, seekWav, file, 0, nullptr)) {
    return AUD_ERROR_FORMAT;
  }
  hasWav = true;
  const int bits = wav.bitsPerSample;
  const bool isPcm = wav.translatedFormatTag == DR_WAVE_FORMAT_PCM &&
                     (bits == 16 || bits == 24 || bits == 32);
  const bool isFloat =
      wav.translatedFormatTag == DR_WAVE_FORMAT_IEEE_FLOAT && bits == 32;
  if (!isPcm && !isFloat) return AUD_ERROR_UNSUPPORTED;
  info.format = AUD_FILE_FORMAT_WAV;
  info.sample_rate = wav.sampleRate;
  info.channels = wav.channels;
  info.bits_per_sample = bits;
  info.is_float = isFloat ? 1 : 0;
  info.frames = static_cast<int64_t>(wav.totalPCMFrameCount);
  readLoops();
  return AUD_OK;
}

void AudFileReader::readLoops() {
  for (uint32_t i = 0; i < wav.metadataCount; i += 1) {
    if (wav.pMetadata[i].type != drwav_metadata_type_smpl) continue;
    const drwav_smpl& smpl = wav.pMetadata[i].data.smpl;
    // dr_wav leaves the list out when its length contradicts the chunk.
    if (smpl.pLoops == nullptr) continue;
    for (uint32_t j = 0; j < smpl.sampleLoopCount; j += 1) {
      if (info.num_loops == AUD_FILE_MAX_LOOPS) return;
      const drwav_smpl_loop& loop = smpl.pLoops[j];
      // dr_wav calls them byte offsets; the chunk counts frames.
      info.loops[info.num_loops++] = {loop.firstSampleByteOffset,
                                      loop.lastSampleByteOffset,
                                      loop.playCount};
    }
  }
}

// ............................................................................
bool AudFileReader::seekTo(int64_t frame) {
  if (position == frame) return true;
  const bool done =
      hasWav ? drwav_seek_to_pcm_frame(&wav, static_cast<uint64_t>(frame))
             : drflac_seek_to_pcm_frame(flac, static_cast<uint64_t>(frame));
  position = done ? frame : -1;
  return done;
}

// Decodes the next frames into the scratch.
int64_t AudFileReader::decode(int64_t frames) {
  const auto count = static_cast<uint64_t>(frames);
  return static_cast<int64_t>(
      hasWav ? drwav_read_pcm_frames_f32(&wav, count, scratch.data())
             : drflac_read_pcm_frames_f32(flac, count, scratch.data()));
}

// Whether the FLAC decoder stands where it counts itself. It skips a block
// with a wrong checksum without a word and goes on with the next one, whose
// header tells its place in the stream.
bool AudFileReader::flacIsInPlace() const {
  const drflac_frame_header& header = flac->currentFLACFrame.header;
  const uint64_t first =
      header.pcmFrameNumber != 0
          ? header.pcmFrameNumber
          : static_cast<uint64_t>(header.flacFrameNumber) *
                flac->maxBlockSizeInPCMFrames;
  return first + header.blockSizeInPCMFrames -
             flac->currentFLACFrame.pcmFramesRemaining ==
         flac->currentPCMFrame;
}

// ############################################################################
AudFileReader* aud_file_reader_open(const char* path, int32_t* result) {
  int32_t ignored = AUD_OK;
  if (result == nullptr) result = &ignored;
  if (path == nullptr) {
    *result = AUD_ERROR_INVALID_ARGUMENT;
    return nullptr;
  }
  std::unique_ptr<AudFileReader> reader(new (std::nothrow) AudFileReader());
  if (reader == nullptr) {
    *result = AUD_ERROR_OUT_OF_MEMORY;
    return nullptr;
  }
  *result = reader->open(path);
  return *result == AUD_OK ? reader.release() : nullptr;
}

int32_t aud_file_reader_info(const AudFileReader* reader, AudFileInfo* info) {
  if (reader == nullptr || info == nullptr ||
      info->struct_size < sizeof(AudFileInfo)) {
    return AUD_ERROR_INVALID_ARGUMENT;
  }
  *info = reader->info;
  return AUD_OK;
}

int64_t aud_file_reader_read(AudFileReader* reader, int64_t start,
                             int64_t frames, float* const* channels) {
  if (reader == nullptr || channels == nullptr || start < 0 || frames < 0) {
    return AUD_ERROR_INVALID_ARGUMENT;
  }
  const int64_t total = reader->info.frames;
  if (start >= total) return 0;
  const int64_t wanted = std::min(frames, total - start);
  if (wanted == 0) return 0;
  if (!reader->seekTo(start)) return AUD_ERROR_FORMAT;

  const int32_t numChannels = reader->info.channels;
  int64_t done = 0;
  while (done < wanted) {
    const int64_t block = std::min(kScratchFrames, wanted - done);
    if (reader->decode(block) != block ||
        (reader->flac != nullptr && !reader->flacIsInPlace())) {
      reader->position = -1;
      return AUD_ERROR_FORMAT;
    }
    for (int32_t c = 0; c < numChannels; c += 1) {
      const float* source = reader->scratch.data() + c;
      float* target = channels[c] + done;
      for (int64_t i = 0; i < block; i += 1) target[i] = source[i * numChannels];
    }
    done += block;
    reader->position += block;
  }
  return done;
}

void aud_file_reader_close(AudFileReader* reader) { delete reader; }
