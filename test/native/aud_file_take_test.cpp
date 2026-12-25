// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The native tests of a take on its own: the ring, the writer thread, the
// files and the hand-over between the threads.

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <signal.h>
#include <sys/resource.h>
#endif

#include "aud_file_take.hpp"
#include "aud_file_test_files.hpp"
#include "aud_test.hpp"

using namespace aud_test;
using aud_file::Take;
using aud_file::TakeReport;
using aud_file::TakeSource;

namespace {

constexpr uint32_t kBlock = 480;

Take::Layout layoutOf(uint32_t channels = 1, double rate = 48000) {
  Take::Layout layout;
  layout.sampleRate = rate;
  layout.maxFrames = 512;
  for (uint32_t& bus : layout.channels) bus = channels;
  return layout;
}

// The value of a ramp at `frame`, exact in 24 bit.
float rampAt(int64_t frame) {
  return static_cast<float>(frame) / 8388608.0f;
}

// Appends the frames `from` to `to` of the ramp to every bus; `armed` to a
// take that waits for its trigger.
void writeRamp(Take& take, int64_t from, int64_t to, uint32_t channels = 1,
               bool armed = false) {
  std::vector<float> block(kBlock);
  while (from < to) {
    const auto n = static_cast<uint32_t>(std::min<int64_t>(kBlock, to - from));
    for (uint32_t f = 0; f < n; ++f) block[f] = rampAt(from + f);
    TakeSource sources[aud_file::kMaxBuses];
    for (TakeSource& source : sources) {
      for (uint32_t c = 0; c < channels; ++c) source.channels[c] = block.data();
    }
    if (armed) {
      take.keep(sources, n);
    } else {
      take.write(sources, n, false);
    }
    from += n;
  }
}

TakeReport reportOf(Take& take) {
  take.waitClosed();
  TakeReport report;
  AUD_CHECK(take.collect(&report));
  return report;
}

// Whether `samples` from `at` on are the ramp from `from` to `to`.
bool isRamp(const std::vector<float>& samples, int64_t at, int64_t from,
            int64_t to) {
  if (at + to - from > static_cast<int64_t>(samples.size())) return false;
  for (int64_t i = from; i < to; ++i) {
    if (samples[static_cast<size_t>(at + i - from)] != rampAt(i)) return false;
  }
  return true;
}

bool isSilent(const std::vector<float>& samples, int64_t from, int64_t to) {
  for (int64_t i = from; i < to; ++i) {
    if (samples[static_cast<size_t>(i)] != 0) return false;
  }
  return true;
}

}  // namespace

// ############################################################################
// Files

AUD_TEST(take_writes_every_bus_from_the_same_frame_to_the_same_frame) {
  Take take;
  AUD_CHECK(take.prepare(layoutOf(2)) == AUD_OK);
  std::string files;
  for (int b = 0; b < 8; ++b) {
    files += pathOf("eight" + std::to_string(b) + ".flac") + "\n";
  }
  AUD_CHECK(take.setFiles(files.c_str()) == AUD_OK);
  AUD_CHECK(take.begin(1.0f));
  writeRamp(take, 0, 50000, 2);
  take.end(AUD_FILE_TAKE_COMPLETE, 77);
  const TakeReport report = reportOf(take);
  AUD_CHECK(report.status == AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(report.first == 77 && report.frames == 50000);
  AUD_CHECK(report.dropped == 0);
  for (int b = 0; b < 8; ++b) {
    const Channels file = readAll(pathOf("eight" + std::to_string(b) + ".flac"));
    AUD_CHECK(file.size() == 2);
    for (const auto& channel : file) {
      AUD_CHECK(channel.size() == 50000 && isRamp(channel, 0, 0, 50000));
    }
    AUD_CHECK(report.buses[b].recorded);
    AUD_CHECK(report.buses[b].peak == rampAt(49999));
    AUD_CHECK(report.buses[b].clipped == 0);
  }
}

AUD_TEST(take_refuses_files_it_cannot_create_and_leaves_none) {
  Take take;
  const std::string good = pathOf("good.flac");
  AUD_CHECK(take.setFiles(good.c_str()) == AUD_ERROR_STATE);
  take.prepare(layoutOf());
  AUD_CHECK(take.setFiles(nullptr) == AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(!take.begin(1));
  AUD_CHECK(take.setFiles((good + "\n" + good).c_str()) ==
            AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(take.setFiles(("\n\n\n\n\n\n\n\n" + good).c_str()) ==
            AUD_ERROR_INVALID_ARGUMENT);
  AUD_CHECK(take.setFiles((good + "\n" + pathOf("missing/x.flac")).c_str()) ==
            AUD_ERROR_NOT_FOUND);
  AUD_CHECK(!exists(good));
  AUD_CHECK(!take.begin(1));
  // The setting that works leaves the take usable.
  AUD_CHECK(take.setFiles(good.c_str()) == AUD_OK);
  AUD_CHECK(exists(good));
  AUD_CHECK(take.begin(1));
  AUD_CHECK(!take.begin(1));
  AUD_CHECK(take.setFiles("") == AUD_ERROR_STATE);
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  // Closed, but not collected: the report would be lost.
  take.waitClosed();
  AUD_CHECK(take.setFiles("") == AUD_ERROR_STATE);
  AUD_CHECK(reportOf(take).frames == 0);
  AUD_CHECK(readAll(good).size() == 1);
  AUD_CHECK(!take.begin(1));
}

AUD_TEST(take_refuses_a_bus_no_file_holds) {
  Take take;
  Take::Layout layout = layoutOf();
  layout.sampleRate = 2000000;
  take.prepare(layout);
  AUD_CHECK(take.setFiles(pathOf("rate.flac").c_str()) ==
            AUD_ERROR_INVALID_ARGUMENT);
}

AUD_TEST(take_deletes_files_nothing_was_recorded_into) {
  const std::string a = pathOf("unused_a.flac");
  const std::string b = pathOf("unused_b.flac");
  {
    Take take;
    take.prepare(layoutOf());
    AUD_CHECK(take.setFiles(a.c_str()) == AUD_OK);
    AUD_CHECK(exists(a));
    AUD_CHECK(take.setFiles(("\n" + b + "\n\n").c_str()) == AUD_OK);
    AUD_CHECK(!exists(a) && exists(b));
    AUD_CHECK(take.setFiles("") == AUD_OK);
    AUD_CHECK(!exists(b) && !take.begin(1));
    AUD_CHECK(take.setFiles(a.c_str()) == AUD_OK);
  }
  AUD_CHECK(!exists(a));
}

AUD_TEST(take_opens_waiting_files_again_for_another_rate) {
  const std::string path = pathOf("rate_change.flac");
  Take take;
  take.prepare(layoutOf());
  take.setFiles(path.c_str());
  AUD_CHECK(take.prepare(layoutOf(1, 44100)) == AUD_OK);
  AUD_CHECK(take.begin(1));
  writeRamp(take, 0, 1000);
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  AUD_CHECK(reportOf(take).frames == 1000);
  AudFileReader* reader = aud_file_reader_open(path.c_str(), nullptr);
  AudFileInfo info{};
  info.struct_size = sizeof(AudFileInfo);
  AUD_CHECK(aud_file_reader_info(reader, &info) == AUD_OK);
  AUD_CHECK(info.sample_rate == 44100 && info.bits_per_sample == 24);
  aud_file_reader_close(reader);
}

AUD_TEST(take_cancelled_leaves_no_file) {
  const std::string path = pathOf("cancelled.flac");
  Take take;
  take.prepare(layoutOf());
  take.setFiles(path.c_str());
  take.begin(1);
  take.hold(true);
  // More than the ring holds, so that a gap waits too.
  writeRamp(take, 0, 100000);
  take.end(AUD_FILE_TAKE_CANCELLED, 5);
  take.hold(false);
  const TakeReport report = reportOf(take);
  AUD_CHECK(report.status == AUD_FILE_TAKE_CANCELLED);
  AUD_CHECK(report.first == 5 && report.frames == 0 && report.dropped == 0);
  AUD_CHECK(!report.buses[0].recorded);
  AUD_CHECK(!exists(path));
}

AUD_TEST(take_destroyed_while_it_runs_closes_its_files) {
  const std::string path = pathOf("destroyed.flac");
  {
    Take take;
    take.prepare(layoutOf());
    take.setFiles(path.c_str());
    take.begin(1);
    take.hold(true);
    writeRamp(take, 0, 20000);
  }
  const Channels file = readAll(path);
  AUD_CHECK(file.size() == 1 && file[0].size() == 20000);
  AUD_CHECK(isRamp(file[0], 0, 0, 20000));
}

// ############################################################################
// Levels

AUD_TEST(take_reports_the_peak_and_the_samples_at_the_limit) {
  Take take;
  take.prepare(layoutOf());
  take.setFiles(pathOf("levels.flac").c_str());
  take.begin(0.5f);
  const std::vector<float> input = {0.1f, -0.25f, 0.2f, 0.7f, 0.05f};
  const std::vector<float> gains = {1, 1, 1, 1, 10};
  TakeSource sources[aud_file::kMaxBuses];
  sources[0].channels[0] = input.data();
  sources[0].gain = 2;
  take.write(sources, 4, false);
  sources[0].gains = gains.data();
  take.write(sources, 5, false);
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  const TakeReport report = reportOf(take);
  // 0.2 -0.5 0.4 1.4, then 0.1 -0.25 0.2 0.7 0.5.
  AUD_CHECK(report.buses[0].peak == 1.4f);
  AUD_CHECK(report.buses[0].clipped == 4);
  const Channels file = readAll(pathOf("levels.flac"));
  AUD_CHECK_NEAR(file[0][1], -0.5, 1e-6);
  AUD_CHECK_NEAR(file[0][3], 1, 1e-6);
  AUD_CHECK_NEAR(file[0][7], 0.7, 1e-6);
  AUD_CHECK_NEAR(file[0][8], 0.5, 1e-6);
}

// ############################################################################
// Overrun

AUD_TEST(take_replaces_what_found_no_room_by_silence) {
  Take take;
  take.prepare(layoutOf());
  const std::string a = pathOf("overrun_a.flac");
  const std::string b = pathOf("overrun_b.flac");
  take.setFiles((a + "\n" + b).c_str());
  AUD_CHECK(take.capacity() == 96000);
  take.begin(1);
  take.hold(true);
  // Three seconds, of which the ring holds two.
  writeRamp(take, 0, 144000);
  take.hold(false);
  // The writer thread catches up; then the frames come through again, and
  // another gap ends the take.
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  for (int i = 0; i < 1000 && !take.isDrained(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  AUD_CHECK(take.isDrained());
  take.hold(true);
  writeRamp(take, 144000, 144000 + 96000 + 960);
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  take.hold(false);
  const TakeReport report = reportOf(take);
  AUD_CHECK(report.status == AUD_FILE_TAKE_OVERRUN);
  AUD_CHECK(report.dropped == 48000 + 960);
  AUD_CHECK(report.frames == 240960);
  for (const std::string& path : {a, b}) {
    const Channels file = readAll(path);
    AUD_CHECK(file.size() == 1 && file[0].size() == 240960);
    if (file.size() != 1 || file[0].size() != 240960) continue;
    AUD_CHECK(isRamp(file[0], 0, 0, 96000));
    AUD_CHECK(isSilent(file[0], 96000, 144000));
    AUD_CHECK(isRamp(file[0], 144000, 144000, 240000));
    AUD_CHECK(isSilent(file[0], 240000, 240960));
  }
}

AUD_TEST(take_waits_for_room_offline) {
  Take take;
  take.prepare(layoutOf());
  take.setFiles(pathOf("offline.flac").c_str());
  take.begin(1);
  std::vector<float> block(512, 0.25f);
  TakeSource sources[aud_file::kMaxBuses];
  sources[0].channels[0] = block.data();
  for (int i = 0; i < 1000; ++i) take.write(sources, 512, true);
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  const TakeReport report = reportOf(take);
  AUD_CHECK(report.status == AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(report.frames == 512000 && report.dropped == 0);
}

#if !defined(_WIN32)
AUD_TEST(take_reports_a_file_that_cannot_be_written) {
  // A file of more than 64 KB is refused, as on a full disk.
  signal(SIGXFSZ, SIG_IGN);
  rlimit before{};
  getrlimit(RLIMIT_FSIZE, &before);
  rlimit small = before;
  small.rlim_cur = 65536;
  setrlimit(RLIMIT_FSIZE, &small);
  Take take;
  take.prepare(layoutOf());
  take.setFiles(pathOf("full.flac").c_str());
  take.begin(1);
  const Channels samples = noise(1, 90000, 24);
  TakeSource sources[aud_file::kMaxBuses];
  for (int64_t f = 0; f < 90000; f += 500) {
    sources[0].channels[0] = samples[0].data() + f;
    take.write(sources, 500, false);
  }
  for (int i = 0; i < 1000 && !take.failed(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  AUD_CHECK(take.failed());
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  const TakeReport report = reportOf(take);
  setrlimit(RLIMIT_FSIZE, &before);
  AUD_CHECK(report.status == AUD_FILE_TAKE_FAILED);
  AUD_CHECK(report.frames == 90000);
  // The next take starts afresh.
  take.setFiles(pathOf("full.flac").c_str());
  AUD_CHECK(!take.failed() && take.begin(1));
  take.end(AUD_FILE_TAKE_COMPLETE, 0);
  AUD_CHECK(reportOf(take).status == AUD_FILE_TAKE_COMPLETE);
}
#endif

// ############################################################################
// Threads

AUD_TEST(take_hands_over_between_the_threads_again_and_again) {
  Take take;
  take.prepare(layoutOf());
  const std::string path = pathOf("again.flac");
  for (int i = 0; i < 100; ++i) {
    AUD_CHECK(take.setFiles(path.c_str()) == AUD_OK);
    TakeReport report;
    std::thread audio([&] {
      AUD_CHECK(take.begin(1));
      writeRamp(take, 0, 30000 + i);
      take.end(AUD_FILE_TAKE_COMPLETE, i);
      while (!take.collect(&report)) std::this_thread::yield();
    });
    audio.join();
    AUD_CHECK(report.frames == 30000 + i && report.first == i);
    AUD_CHECK(report.status == AUD_FILE_TAKE_COMPLETE);
  }
  const Channels file = readAll(path);
  AUD_CHECK(file.size() == 1 && isRamp(file[0], 0, 0, 30099));
}

// ############################################################################
// Armed

AUD_TEST(take_armed_begins_the_pre_roll_before_its_trigger) {
  const std::string a = pathOf("armed_a.flac");
  const std::string b = pathOf("armed_b.flac");
  Take take;
  AUD_CHECK(take.prepare(layoutOf()) == AUD_OK);
  AUD_CHECK(!take.arm(1.0f));
  // Five seconds, and right behind arm; a take before left other samples.
  for (const int64_t armed : {240000, 100, 0}) {
    for (const int64_t preRoll : {0, 1, 9600, 24000}) {
      AUD_CHECK(take.setFiles((a + "\n" + b).c_str()) == AUD_OK);
      AUD_CHECK(take.arm(1.0f));
      writeRamp(take, 1, 1 + armed, 1, true);
      take.trigger(preRoll);
      writeRamp(take, 1 + armed, 1 + armed + 3000);
      take.end(AUD_FILE_TAKE_COMPLETE, 5);
      const TakeReport report = reportOf(take);
      AUD_CHECK(report.status == AUD_FILE_TAKE_COMPLETE);
      AUD_CHECK(report.frames == preRoll + 3000 && report.dropped == 0);
      const int64_t silent = std::max<int64_t>(0, preRoll - armed);
      for (const std::string& path : {a, b}) {
        const std::vector<float> file = readAll(path)[0];
        AUD_CHECK(static_cast<int64_t>(file.size()) == preRoll + 3000);
        AUD_CHECK(isSilent(file, 0, silent));
        AUD_CHECK(isRamp(file, silent, 1 + armed - preRoll + silent,
                         1 + armed + 3000));
      }
    }
  }
}

AUD_TEST(take_armed_and_never_triggered_leaves_no_file) {
  const std::string path = pathOf("disarmed.flac");
  Take take;
  AUD_CHECK(take.prepare(layoutOf()) == AUD_OK);
  for (const int32_t status : {AUD_FILE_TAKE_CANCELLED, AUD_FILE_TAKE_CUT}) {
    AUD_CHECK(take.setFiles(path.c_str()) == AUD_OK);
    AUD_CHECK(take.arm(1.0f));
    AUD_CHECK(take.setFiles("") == AUD_ERROR_STATE);
    writeRamp(take, 0, 5000, 1, true);
    take.end(status, 9);
    const TakeReport report = reportOf(take);
    AUD_CHECK(report.status == status && report.first == 9);
    AUD_CHECK(report.frames == 0 && !report.buses[0].recorded);
    AUD_CHECK(!exists(path));
  }
  {
    Take gone;
    AUD_CHECK(gone.prepare(layoutOf()) == AUD_OK);
    AUD_CHECK(gone.setFiles(path.c_str()) == AUD_OK);
    AUD_CHECK(gone.arm(1.0f));
  }
  AUD_CHECK(!exists(path));
}

AUD_TEST(take_triggers_again_and_again) {
  const std::string path = pathOf("triggers.flac");
  Take take;
  AUD_CHECK(take.prepare(layoutOf()) == AUD_OK);
  int64_t wrong = 0;
  for (int i = 0; i < 1000; ++i) {
    AUD_CHECK(take.setFiles(path.c_str()) == AUD_OK);
    AUD_CHECK(take.arm(1.0f));
    writeRamp(take, 0, 960, 1, true);
    take.trigger(500);
    writeRamp(take, 960, 1920);
    take.end(AUD_FILE_TAKE_COMPLETE, 0);
    if (reportOf(take).frames != 1460) wrong += 1;
  }
  AUD_CHECK(wrong == 0);
  AUD_CHECK(isRamp(readAll(path)[0], 0, 460, 1920));
}
