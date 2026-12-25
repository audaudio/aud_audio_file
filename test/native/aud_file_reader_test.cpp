// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include <cstring>
#include <thread>

#include "aud_file_test_files.hpp"
#include "aud_test.hpp"

using namespace aud_test;

namespace {

int32_t openError(const std::string& path) {
  int32_t result = AUD_OK;
  AudFileReader* reader = aud_file_reader_open(path.c_str(), &result);
  AUD_CHECK(reader == nullptr);
  aud_file_reader_close(reader);
  return result;
}

AudFileInfo infoOf(const std::string& path) {
  AudFileInfo info{};
  info.struct_size = sizeof(info);
  AudFileReader* reader = aud_file_reader_open(path.c_str(), nullptr);
  AUD_CHECK(reader != nullptr);
  AUD_CHECK(aud_file_reader_info(reader, &info) == AUD_OK);
  aud_file_reader_close(reader);
  return info;
}

// The samples as the bytes of a WAV file.
Bytes pcmOf(const Channels& channels, int bits) {
  Bytes bytes;
  const double scale = std::ldexp(1.0, bits - 1);
  for (size_t i = 0; i < channels[0].size(); i += 1) {
    for (const auto& channel : channels) {
      const auto value = static_cast<int64_t>(channel[i] * scale);
      for (int shift = 0; shift < bits; shift += 8) {
        bytes.push_back(static_cast<uint8_t>((value >> shift) & 0xFF));
      }
    }
  }
  return bytes;
}

Bytes floatsOf(const Channels& channels) {
  Bytes bytes;
  for (size_t i = 0; i < channels[0].size(); i += 1) {
    for (const auto& channel : channels) {
      uint8_t raw[4];
      std::memcpy(raw, &channel[i], 4);
      bytes.insert(bytes.end(), raw, raw + 4);
    }
  }
  return bytes;
}

// Every range, in an order that seeks both ways, equals the samples cut to
// it.
void checkRanges(const std::string& path, const Channels& samples) {
  const auto total = static_cast<int64_t>(samples[0].size());
  AudFileReader* reader = aud_file_reader_open(path.c_str(), nullptr);
  AUD_CHECK(reader != nullptr);
  if (reader == nullptr) return;
  const int64_t starts[] = {0,    4096, 4095, 1,         8192, 8191,
                            4097, 0,    5000, total - 1, 12288};
  const int64_t lengths[] = {1, 2, 4095, 4096, 4097, 9000};
  for (const int64_t start : starts) {
    for (const int64_t length : lengths) {
      const int64_t expected = std::min(length, total - start);
      int64_t result = 0;
      const Channels read = readRange(reader, start, length, &result);
      AUD_CHECK(result == expected);
      AUD_CHECK(read == cut(samples, start, expected));
    }
  }
  // One read after the other needs no seek.
  int64_t position = 0;
  while (position < total) {
    int64_t result = 0;
    const Channels read = readRange(reader, position, 1500, &result);
    AUD_CHECK(result > 0);
    if (result <= 0) break;
    AUD_CHECK(read == cut(samples, position, result));
    position += result;
  }
  // Behind the end.
  int64_t result = -1;
  readRange(reader, total, 10, &result);
  AUD_CHECK(result == 0);
  readRange(reader, total + 1000, 10, &result);
  AUD_CHECK(result == 0);
  aud_file_reader_close(reader);
}

}  // namespace

// ............................................................................
AUD_TEST(reader_tells_what_a_flac_file_holds) {
  AUD_CHECK(writeFlac(pathOf("info.flac"), noise(3, 12345, 16), 16) == AUD_OK);
  const AudFileInfo info = infoOf(pathOf("info.flac"));
  AUD_CHECK(info.format == AUD_FILE_FORMAT_FLAC);
  AUD_CHECK(info.frames == 12345);
  AUD_CHECK(info.sample_rate == 48000);
  AUD_CHECK(info.channels == 3);
  AUD_CHECK(info.bits_per_sample == 16);
  AUD_CHECK(info.is_float == 0);
  AUD_CHECK(info.num_loops == 0);
}

AUD_TEST(reader_ranges_of_flac_equal_the_whole_cut_to_them) {
  const Channels samples = noise(2, 20000, 24);
  AUD_CHECK(writeFlac(pathOf("ranges.flac"), samples, 24) == AUD_OK);
  checkRanges(pathOf("ranges.flac"), samples);
}

AUD_TEST(reader_counts_a_flac_file_that_hides_its_length) {
  const Channels samples = noise(2, 20000, 24);
  const std::string path = pathOf("unknown.flac");
  AUD_CHECK(writeFlac(path, samples, 24) == AUD_OK);
  // The 36 bits of the length: the low half of byte 21 to byte 25.
  Bytes bytes = readBytes(path);
  bytes[21] &= 0xF0;
  for (int i = 22; i < 26; i += 1) bytes[i] = 0;
  writeBytes(path, bytes);
  AUD_CHECK(infoOf(path).frames == 20000);
  checkRanges(path, samples);
}

// ............................................................................
AUD_TEST(reader_ranges_of_wav_equal_the_whole_cut_to_them) {
  for (const int bits : {16, 24}) {
    const Channels samples = noise(2, 20000, bits);
    writeBytes(pathOf("pcm.wav"), wavOf(1, 2, bits, pcmOf(samples, bits)));
    checkRanges(pathOf("pcm.wav"), samples);
    const AudFileInfo info = infoOf(pathOf("pcm.wav"));
    AUD_CHECK(info.format == AUD_FILE_FORMAT_WAV);
    AUD_CHECK(info.frames == 20000);
    AUD_CHECK(info.bits_per_sample == bits);
    AUD_CHECK(info.is_float == 0);
  }
  // 24 of the 32 bits, which is what a float holds.
  const Channels samples = noise(2, 20000, 24);
  writeBytes(pathOf("pcm32.wav"), wavOf(1, 2, 32, pcmOf(samples, 32)));
  checkRanges(pathOf("pcm32.wav"), samples);
}

AUD_TEST(reader_takes_float_wav_as_it_is) {
  Channels samples = noise(1, 20000, 24);
  samples[0][5] = 3.5f;  // louder than full scale stays so
  writeBytes(pathOf("float.wav"), wavOf(3, 1, 32, floatsOf(samples)));
  checkRanges(pathOf("float.wav"), samples);
  const AudFileInfo info = infoOf(pathOf("float.wav"));
  AUD_CHECK(info.is_float == 1);
  AUD_CHECK(info.bits_per_sample == 32);
}

AUD_TEST(reader_takes_extensible_wav) {
  const Channels samples = noise(2, 500, 24);
  writeBytes(pathOf("ext.wav"),
             wavOf(1, 2, 24, pcmOf(samples, 24), nullptr, true));
  AUD_CHECK(readAll(pathOf("ext.wav")) == samples);
  writeBytes(pathOf("extf.wav"),
             wavOf(3, 2, 32, floatsOf(samples), nullptr, true));
  AUD_CHECK(readAll(pathOf("extf.wav")) == samples);
  AUD_CHECK(infoOf(pathOf("extf.wav")).is_float == 1);
}

AUD_TEST(reader_tells_the_loops_of_wav) {
  const Channels samples = noise(2, 1000, 16);
  Smpl smpl{{{100, 499, 0}, {600, 899, 3}}};
  writeBytes(pathOf("loops.wav"), wavOf(1, 2, 16, pcmOf(samples, 16), &smpl));
  const AudFileInfo info = infoOf(pathOf("loops.wav"));
  AUD_CHECK(info.num_loops == 2);
  AUD_CHECK(info.loops[0].start == 100);
  AUD_CHECK(info.loops[0].end == 499);
  AUD_CHECK(info.loops[0].count == 0);
  AUD_CHECK(info.loops[1].start == 600);
  AUD_CHECK(info.loops[1].end == 899);
  AUD_CHECK(info.loops[1].count == 3);
  AUD_CHECK(readAll(pathOf("loops.wav")) == samples);

  // More loops than the info holds.
  smpl.loops.assign(12, {1, 2, 0});
  writeBytes(pathOf("many.wav"), wavOf(1, 2, 16, pcmOf(samples, 16), &smpl));
  AUD_CHECK(infoOf(pathOf("many.wav")).num_loops == AUD_FILE_MAX_LOOPS);
}

// ............................................................................
AUD_TEST(reader_refuses_what_is_no_audio_file) {
  AUD_CHECK(openError(pathOf("missing.flac")) == AUD_ERROR_NOT_FOUND);
  writeBytes(pathOf("empty.flac"), {});
  AUD_CHECK(openError(pathOf("empty.flac")) == AUD_ERROR_FORMAT);
  const std::string text = "This is a text, not a sound.";
  writeBytes(pathOf("text.wav"), Bytes(text.begin(), text.end()));
  AUD_CHECK(openError(pathOf("text.wav")) == AUD_ERROR_FORMAT);
  writeBytes(pathOf("magic.flac"), {'f', 'L', 'a', 'C'});
  AUD_CHECK(openError(pathOf("magic.flac")) == AUD_ERROR_FORMAT);
  writeBytes(pathOf("magic.wav"), {'R', 'I', 'F', 'F'});
  AUD_CHECK(openError(pathOf("magic.wav")) == AUD_ERROR_FORMAT);
  // 8 bit is PCM, but none of the depths that are read.
  writeBytes(pathOf("eight.wav"), wavOf(1, 1, 8, Bytes(100, 128)));
  AUD_CHECK(openError(pathOf("eight.wav")) == AUD_ERROR_UNSUPPORTED);
  // A folder.
  AUD_CHECK(openError(pathOf(".")) != AUD_OK);
}

AUD_TEST(reader_reports_files_that_are_cut_off) {
  const Channels samples = noise(2, 50000, 24);
  AUD_CHECK(writeFlac(pathOf("whole.flac"), samples, 24) == AUD_OK);
  Bytes flac = readBytes(pathOf("whole.flac"));
  flac.resize(flac.size() / 2);
  writeBytes(pathOf("half.flac"), flac);
  Bytes wav = wavOf(1, 2, 24, pcmOf(samples, 24));
  wav.resize(wav.size() / 2);
  writeBytes(pathOf("half.wav"), wav);
  for (const char* name : {"half.flac", "half.wav"}) {
    AUD_CHECK(infoOf(pathOf(name)).frames == 50000);
    AudFileReader* reader =
        aud_file_reader_open(pathOf(name).c_str(), nullptr);
    int64_t result = 0;
    readRange(reader, 0, 50000, &result);
    AUD_CHECK(result == AUD_ERROR_FORMAT);
    readRange(reader, 45000, 100, &result);
    AUD_CHECK(result == AUD_ERROR_FORMAT);
    // What is there is still read.
    const Channels read = readRange(reader, 1000, 5000, &result);
    AUD_CHECK(result == 5000);
    AUD_CHECK(read == cut(samples, 1000, 5000));
    aud_file_reader_close(reader);
  }
}

AUD_TEST(reader_reports_a_damaged_block) {
  const Channels samples = noise(2, 50000, 24);
  AUD_CHECK(writeFlac(pathOf("ok.flac"), samples, 24) == AUD_OK);
  Bytes bytes = readBytes(pathOf("ok.flac"));
  bytes[bytes.size() / 2] ^= 0xFF;
  writeBytes(pathOf("damaged.flac"), bytes);
  AudFileReader* reader =
      aud_file_reader_open(pathOf("damaged.flac").c_str(), nullptr);
  int64_t result = 0;
  // The damage lies around frame 25000: a range that ends far before the
  // end of the file must not give shifted samples either.
  readRange(reader, 15000, 20000, &result);
  AUD_CHECK(result == AUD_ERROR_FORMAT);
  Channels read = readRange(reader, 0, 15000, &result);
  AUD_CHECK(result == 15000);
  AUD_CHECK(read == cut(samples, 0, 15000));
  read = readRange(reader, 40000, 5000, &result);
  AUD_CHECK(result == 5000);
  AUD_CHECK(read == cut(samples, 40000, 5000));
  aud_file_reader_close(reader);
}

AUD_TEST(reader_checks_its_arguments) {
  AUD_CHECK(writeFlac(pathOf("args.flac"), noise(1, 10, 24), 24) == AUD_OK);
  AudFileReader* reader =
      aud_file_reader_open(pathOf("args.flac").c_str(), nullptr);
  AudFileInfo info{};
  AUD_CHECK(aud_file_reader_info(reader, &info) == AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(aud_file_reader_info(reader, nullptr) ==
            AUD_ERROR_INVALID_ARGUMENT);
  float sample = 0;
  float* channels[] = {&sample};
  AUD_CHECK(aud_file_reader_read(reader, -1, 1, channels) ==
            AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(aud_file_reader_read(reader, 0, -1, channels) ==
            AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(aud_file_reader_read(reader, 0, 0, channels) == 0);
  AUD_CHECK(aud_file_reader_read(nullptr, 0, 1, channels) ==
            AUD_ERROR_INVALID_ARGUMENT);
  aud_file_reader_close(reader);
  AUD_CHECK(aud_file_reader_open(nullptr, nullptr) == nullptr);
}

// The thread sanitizer sees what several files share.
AUD_TEST(files_are_read_and_written_on_several_threads) {
  std::vector<std::thread> threads;
  std::vector<int> equal(4, 0);
  for (int i = 0; i < 4; i += 1) {
    threads.emplace_back([i, &equal] {
      const Channels samples = noise(i + 1, 20000, 24);
      const std::string path = pathOf("t" + std::to_string(i) + ".flac");
      equal[i] = writeFlac(path, samples, 24) == AUD_OK &&
                 readAll(path) == samples;
    });
  }
  for (auto& thread : threads) thread.join();
  AUD_CHECK(equal == std::vector<int>(4, 1));
}
