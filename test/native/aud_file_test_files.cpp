// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include "aud_file_test_files.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>

#include "aud_test.hpp"

namespace fs = std::filesystem;

namespace aud_test {

namespace {

struct Folder {
  Folder() {
    std::random_device random;
    path = fs::temp_directory_path() /
           ("aud_file_test_" + std::to_string(random()));
    fs::create_directories(path);
  }
  ~Folder() { fs::remove_all(path); }
  fs::path path;
};

void add16(Bytes& bytes, uint32_t value) {
  bytes.push_back(value & 0xFF);
  bytes.push_back((value >> 8) & 0xFF);
}

void add32(Bytes& bytes, uint32_t value) {
  add16(bytes, value & 0xFFFF);
  add16(bytes, value >> 16);
}

void addText(Bytes& bytes, const char* text) {
  while (*text != 0) bytes.push_back(static_cast<uint8_t>(*text++));
}

}  // namespace

std::string pathOf(const std::string& name) {
  static Folder folder;
  return (folder.path / name).string();
}

bool exists(const std::string& path) { return fs::exists(path); }

Bytes readBytes(const std::string& path) {
  Bytes bytes(static_cast<size_t>(fs::file_size(path)));
  std::FILE* file = std::fopen(path.c_str(), "rb");
  const size_t read = std::fread(bytes.data(), 1, bytes.size(), file);
  std::fclose(file);
  bytes.resize(read);
  return bytes;
}

void writeBytes(const std::string& path, const Bytes& bytes) {
  std::FILE* file = std::fopen(path.c_str(), "wb");
  std::fwrite(bytes.data(), 1, bytes.size(), file);
  std::fclose(file);
}

Channels noise(int channels, int64_t frames, int bits) {
  const int32_t scale = 1 << (bits - 1);
  std::mt19937 random(static_cast<uint32_t>(channels * 100 + bits));
  std::uniform_int_distribution<int32_t> value(-scale, scale - 1);
  Channels result(channels);
  for (auto& channel : result) {
    channel.resize(static_cast<size_t>(frames));
    for (float& sample : channel) {
      sample = static_cast<float>(value(random)) / static_cast<float>(scale);
    }
    if (frames > 1) {
      channel[0] = -1.0f;
      channel[1] = static_cast<float>(scale - 1) / static_cast<float>(scale);
    }
  }
  return result;
}

std::vector<const float*> pointersOf(const Channels& channels,
                                     int64_t offset) {
  std::vector<const float*> result;
  for (const auto& channel : channels) {
    result.push_back(channel.data() + offset);
  }
  return result;
}

AudFileWriterConfig configOf(int channels, int bits, int dither) {
  AudFileWriterConfig config{};
  config.struct_size = sizeof(config);
  config.channels = channels;
  config.sample_rate = 48000;
  config.bits_per_sample = bits;
  config.dither = dither;
  config.compression = 5;
  return config;
}

int32_t writeFlac(const std::string& path, const Channels& channels, int bits,
                  int64_t block, int dither) {
  const auto config = configOf(static_cast<int>(channels.size()), bits, dither);
  int32_t result = AUD_OK;
  AudFileWriter* writer = aud_file_writer_create(path.c_str(), &config, &result);
  if (writer == nullptr) return result;
  const auto frames = static_cast<int64_t>(channels[0].size());
  for (int64_t done = 0; done < frames; done += block) {
    result = aud_file_writer_write(writer, pointersOf(channels, done).data(),
                                   std::min(block, frames - done));
    if (result != AUD_OK) break;
  }
  const int32_t finished = aud_file_writer_finish(writer, nullptr);
  return result != AUD_OK ? result : finished;
}

Channels readRange(AudFileReader* reader, int64_t start, int64_t frames,
                   int64_t* result) {
  AudFileInfo info{};
  info.struct_size = sizeof(info);
  aud_file_reader_info(reader, &info);
  Channels channels(info.channels,
                    std::vector<float>(static_cast<size_t>(frames)));
  std::vector<float*> pointers;
  for (auto& channel : channels) pointers.push_back(channel.data());
  *result = aud_file_reader_read(reader, start, frames, pointers.data());
  for (auto& channel : channels) {
    channel.resize(static_cast<size_t>(std::max<int64_t>(*result, 0)));
  }
  return channels;
}

Channels readAll(const std::string& path) {
  AudFileReader* reader = aud_file_reader_open(path.c_str(), nullptr);
  if (reader == nullptr) return {};
  AudFileInfo info{};
  info.struct_size = sizeof(info);
  aud_file_reader_info(reader, &info);
  int64_t result = 0;
  Channels channels = readRange(reader, 0, info.frames, &result);
  aud_file_reader_close(reader);
  return result == info.frames ? channels : Channels{};
}

Channels cut(const Channels& channels, int64_t start, int64_t frames) {
  Channels result;
  for (const auto& channel : channels) {
    result.emplace_back(channel.begin() + start,
                        channel.begin() + start + frames);
  }
  return result;
}

Bytes wavOf(int format, int channels, int bits, const Bytes& data,
            const Smpl* smpl, bool extensible) {
  const int frameBytes = channels * bits / 8;
  Bytes body;
  addText(body, "WAVEfmt ");
  add32(body, extensible ? 40 : 16);
  add16(body, extensible ? 0xFFFE : format);
  add16(body, channels);
  add32(body, 48000);
  add32(body, 48000 * frameBytes);
  add16(body, frameBytes);
  add16(body, bits);
  if (extensible) {
    add16(body, 22);
    add16(body, bits);
    add32(body, (1u << channels) - 1);
    // The sub format: a GUID that begins with the format.
    add16(body, format);
    for (const int byte : {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00,
                           0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}) {
      body.push_back(static_cast<uint8_t>(byte));
    }
  }
  addText(body, "data");
  add32(body, static_cast<uint32_t>(data.size()));
  body.insert(body.end(), data.begin(), data.end());
  if (data.size() % 2 == 1) body.push_back(0);
  if (smpl != nullptr) {
    addText(body, "smpl");
    add32(body, static_cast<uint32_t>(36 + 24 * smpl->loops.size()));
    for (const uint32_t value : {0, 0, 20833, 60, 0, 0, 0}) add32(body, value);
    add32(body, static_cast<uint32_t>(smpl->loops.size()));
    add32(body, 0);
    for (size_t i = 0; i < smpl->loops.size(); i += 1) {
      add32(body, static_cast<uint32_t>(i));
      add32(body, 0);
      add32(body, smpl->loops[i].start);
      add32(body, smpl->loops[i].end);
      add32(body, 0);
      add32(body, smpl->loops[i].count);
    }
  }
  Bytes result;
  addText(result, "RIFF");
  add32(result, static_cast<uint32_t>(body.size()));
  result.insert(result.end(), body.begin(), body.end());
  return result;
}

}  // namespace aud_test

int main() { return aud_test::run(); }
