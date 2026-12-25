// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include <cmath>
#include <limits>

#include "aud_file_test_files.hpp"
#include "aud_test.hpp"

using namespace aud_test;

AUD_TEST(writer_24_bit_comes_back_sample_for_sample) {
  const Channels samples = noise(2, 100000, 24);
  AUD_CHECK(writeFlac(pathOf("w24.flac"), samples, 24) == AUD_OK);
  AUD_CHECK(readAll(pathOf("w24.flac")) == samples);
}

AUD_TEST(writer_16_bit_without_dither_comes_back_sample_for_sample) {
  const Channels samples = noise(2, 100000, 16);
  AUD_CHECK(writeFlac(pathOf("w16.flac"), samples, 16) == AUD_OK);
  AUD_CHECK(readAll(pathOf("w16.flac")) == samples);
}

AUD_TEST(writer_takes_one_to_eight_channels) {
  for (int channels = 1; channels <= 8; channels += 1) {
    const Channels samples = noise(channels, 5000, 24);
    AUD_CHECK(writeFlac(pathOf("ch.flac"), samples, 24) == AUD_OK);
    AUD_CHECK(readAll(pathOf("ch.flac")) == samples);
  }
}

AUD_TEST(writer_takes_blocks_of_any_size) {
  const Channels few = noise(2, 300, 24);
  AUD_CHECK(writeFlac(pathOf("one.flac"), few, 24, 1) == AUD_OK);
  AUD_CHECK(readAll(pathOf("one.flac")) == few);
  const Channels many = noise(2, 65536 * 2 + 7, 24);
  AUD_CHECK(writeFlac(pathOf("big.flac"), many, 24, 65536) == AUD_OK);
  AUD_CHECK(readAll(pathOf("big.flac")) == many);
}

AUD_TEST(writer_takes_every_compression_and_odd_rates) {
  const Channels samples = noise(2, 20000, 24);
  for (int level = 0; level <= 8; level += 1) {
    for (const double rate : {8000.0, 44100.0, 96001.0, 192000.0}) {
      auto config = configOf(2, 24);
      config.compression = level;
      config.sample_rate = rate;
      AudFileWriter* writer =
          aud_file_writer_create(pathOf("c.flac").c_str(), &config, nullptr);
      AUD_CHECK(writer != nullptr);
      if (writer == nullptr) return;
      AUD_CHECK(aud_file_writer_write(writer, pointersOf(samples).data(),
                                      20000) == AUD_OK);
      int64_t frames = 0;
      AUD_CHECK(aud_file_writer_finish(writer, &frames) == AUD_OK);
      AUD_CHECK(frames == 20000);
      AUD_CHECK(readAll(pathOf("c.flac")) == samples);
      AudFileReader* reader =
          aud_file_reader_open(pathOf("c.flac").c_str(), nullptr);
      AudFileInfo info{};
      info.struct_size = sizeof(info);
      AUD_CHECK(aud_file_reader_info(reader, &info) == AUD_OK);
      AUD_CHECK(info.sample_rate == rate);
      aud_file_reader_close(reader);
    }
  }
}

AUD_TEST(writer_clamps_and_silences_nan) {
  const float inf = std::numeric_limits<float>::infinity();
  const Channels samples = {{1.0f, 1.5f, inf, -1.0f, -7.0f, -inf,
                             std::numeric_limits<float>::quiet_NaN()}};
  for (const int bits : {16, 24}) {
    for (const int dither :
         {AUD_FILE_DITHER_NONE, AUD_FILE_DITHER_TRIANGULAR}) {
      AUD_CHECK(writeFlac(pathOf("clamp.flac"), samples, bits, 1000, dither) ==
                AUD_OK);
      const Channels read = readAll(pathOf("clamp.flac"));
      AUD_CHECK(read.size() == 1);
      const double step = std::ldexp(1.0, 1 - bits);
      const double tolerance = dither == AUD_FILE_DITHER_NONE ? 0 : 2 * step;
      for (const int i : {0, 1, 2}) {
        AUD_CHECK_NEAR(read[0][i], 1.0 - step, tolerance);
      }
      for (const int i : {3, 4, 5}) AUD_CHECK_NEAR(read[0][i], -1.0, tolerance);
      AUD_CHECK_NEAR(read[0][6], 0.0, tolerance);
    }
  }
}

AUD_TEST(writer_dithers_with_a_triangular_distribution) {
  // Between two steps, plain rounding gives one of them only.
  const double step = std::ldexp(1.0, -15);
  const Channels samples = {
      std::vector<float>(200000, static_cast<float>(0.25 * step))};
  const std::string path = pathOf("dither.flac");
  AUD_CHECK(writeFlac(path, samples, 16, 1000, AUD_FILE_DITHER_TRIANGULAR) ==
            AUD_OK);
  const Channels read = readAll(path);
  AUD_CHECK(read.size() == 1);
  double sum = 0;
  double squares = 0;
  double peak = 0;
  for (const float sample : read[0]) {
    const double error = sample / step - 0.25;
    sum += error;
    squares += error * error;
    peak = std::fmax(peak, std::fabs(error));
  }
  const double count = static_cast<double>(read[0].size());
  // The mean survives, and the error has the constant power of a quarter
  // step that this distribution is used for.
  AUD_CHECK_NEAR(sum / count, 0, 0.01);
  AUD_CHECK_NEAR(squares / count, 0.25, 0.01);
  AUD_CHECK(peak <= 1.5);

  // The same samples give the same file.
  const Bytes first = readBytes(path);
  AUD_CHECK(writeFlac(path, samples, 16, 777, AUD_FILE_DITHER_TRIANGULAR) ==
            AUD_OK);
  AUD_CHECK(readBytes(path) == first);
}

AUD_TEST(writer_without_frames_gives_an_empty_file) {
  AUD_CHECK(writeFlac(pathOf("none.flac"), {{}, {}}, 24) == AUD_OK);
  AudFileReader* reader =
      aud_file_reader_open(pathOf("none.flac").c_str(), nullptr);
  AUD_CHECK(reader != nullptr);
  int64_t result = -1;
  readRange(reader, 0, 10, &result);
  AUD_CHECK(result == 0);
  aud_file_reader_close(reader);
}

AUD_TEST(writer_abort_leaves_no_file) {
  const Channels samples = noise(1, 10000, 24);
  const auto config = configOf(1, 24);
  const std::string path = pathOf("abort.flac");
  AudFileWriter* writer =
      aud_file_writer_create(path.c_str(), &config, nullptr);
  AUD_CHECK(aud_file_writer_write(writer, pointersOf(samples).data(), 10000) ==
            AUD_OK);
  AUD_CHECK(exists(path));
  aud_file_writer_abort(writer);
  AUD_CHECK(!exists(path));
  aud_file_writer_abort(nullptr);
}

AUD_TEST(writer_opens_paths_beyond_ascii) {
  const Channels samples = noise(1, 100, 24);
  const std::string path = pathOf("Gr\xC3\xBC\xC3\x9F" "e \xE9\x9F\xB3.flac");
  AUD_CHECK(writeFlac(path, samples, 24) == AUD_OK);
  AUD_CHECK(readAll(path) == samples);
}

AUD_TEST(writer_refuses_what_it_cannot_write) {
  int32_t result = AUD_OK;
  const auto create = [&](const std::string& path,
                          const AudFileWriterConfig& config) {
    result = AUD_OK;
    AudFileWriter* writer =
        aud_file_writer_create(path.c_str(), &config, &result);
    AUD_CHECK(writer == nullptr);
    aud_file_writer_abort(writer);
    return result;
  };
  AUD_CHECK(create(pathOf("no/folder.flac"), configOf(2, 24)) ==
            AUD_ERROR_NOT_FOUND);

  // An existing file survives a config that is refused.
  const std::string kept = pathOf("kept.flac");
  writeBytes(kept, {1, 2, 3});
  const auto refused = [&](void (*change)(AudFileWriterConfig&)) {
    auto config = configOf(2, 24);
    change(config);
    AUD_CHECK(create(kept, config) == AUD_ERROR_INVALID_ARGUMENT);
  };
  refused([](AudFileWriterConfig& c) { c.struct_size = 4; });
  refused([](AudFileWriterConfig& c) { c.channels = 0; });
  refused([](AudFileWriterConfig& c) { c.channels = 9; });
  refused([](AudFileWriterConfig& c) { c.bits_per_sample = 20; });
  refused([](AudFileWriterConfig& c) { c.sample_rate = 0; });
  refused([](AudFileWriterConfig& c) { c.sample_rate = 44100.5; });
  refused([](AudFileWriterConfig& c) { c.sample_rate = 1048576; });
  refused([](AudFileWriterConfig& c) { c.sample_rate = std::nan(""); });
  refused([](AudFileWriterConfig& c) { c.dither = 2; });
  refused([](AudFileWriterConfig& c) { c.compression = 9; });
  refused([](AudFileWriterConfig& c) { c.compression = -1; });
  AUD_CHECK(readBytes(kept) == (Bytes{1, 2, 3}));

  AUD_CHECK(aud_file_writer_create(nullptr, nullptr, nullptr) == nullptr);
  AUD_CHECK(aud_file_writer_write(nullptr, nullptr, 0) ==
            AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(aud_file_writer_finish(nullptr, nullptr) ==
            AUD_ERROR_INVALID_ARGUMENT);
}

#if defined(__linux__)
AUD_TEST(writer_reports_a_full_disk) {
  const Channels samples = noise(2, 100000, 24);
  AUD_CHECK(writeFlac("/dev/full", samples, 24) == AUD_ERROR_FAILED);
}
#endif
