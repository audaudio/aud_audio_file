// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// A take of the recorder: up to eight buses that are written into one FLAC
// file each, all from the same frame to the same frame. The audio thread
// puts the frames into a ring, a thread of the take encodes and writes them.
//
// Who owns the files and the rings is told by the phase, so no lock is
// needed: the control thread opens the files, the audio thread claims them
// for a take and fills the rings, the writer thread empties them, closes the
// files and leaves a report, which the audio thread collects.
//
//   idle -> opening -> ready -> running -> ending -> closed -> idle
//          [control]           [realtime]           [writer]  [realtime]
//
// Between ready and running a take may be armed: the audio thread fills the
// rings, the oldest frames give way, and the writer thread leaves them alone
// until the take is triggered.

#ifndef AUD_FILE_TAKE_HPP
#define AUD_FILE_TAKE_HPP

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "aud_audio_file.h"
#include "aud_semaphore.hpp"
#include "aud_spsc_queue.hpp"

namespace aud_file {

// The buses of a take.
constexpr uint32_t kMaxBuses = AUD_FILE_RECORDER_BUSES;

// The channels of a bus, as many as a FLAC file holds.
constexpr uint32_t kMaxChannels = 8;

// What the rings hold, in seconds: how long the writer thread may be held up
// before frames are lost.
constexpr double kRingSeconds = 2.0;

// What a bus of a finished take reports.
struct TakeBus {
  bool recorded = false;
  // The largest absolute sample, above 1 when it was clamped in the file.
  float peak = 0;
  // The samples at or above the limit.
  int64_t clipped = 0;
};

// What a finished take reports.
struct TakeReport {
  // The sample position of the first frame.
  int64_t first = 0;
  // The frames of every file.
  int64_t frames = 0;
  // One of AUD_FILE_TAKE_*.
  int32_t status = AUD_FILE_TAKE_COMPLETE;
  // The frames that are silence because the rings were full.
  int64_t dropped = 0;
  TakeBus buses[kMaxBuses];
};

// The frames a bus gives to a write.
struct TakeSource {
  // One pointer per channel, to the first frame.
  const float* channels[kMaxChannels] = {};
  // The gain, one per frame or NULL when `gain` holds for all.
  const float* gains = nullptr;
  float gain = 1;
};

class Take {
 public:
  // What the files hold.
  struct Layout {
    double sampleRate = 0;
    uint32_t maxFrames = 0;
    uint32_t channels[kMaxBuses] = {};
  };

  Take();

  // [control] Ends a take that runs as cut, which keeps its files, and
  // deletes files no take was recorded into. The audio thread is gone.
  ~Take();

  Take(const Take&) = delete;
  Take& operator=(const Take&) = delete;

  // [control] Sets what the files hold; opens files that wait for a take
  // again when that changes. No take runs.
  int32_t prepare(const Layout& layout);

  // [control] Creates the files of the next take, one path per line and bus;
  // an empty line leaves the bus out. Files that wait for a take are deleted
  // first; without any path nothing is opened. Returns AUD_OK,
  // AUD_ERROR_INVALID_ARGUMENT for more paths than buses or a path given
  // twice, AUD_ERROR_STATE before prepare and while a take runs, or the code
  // of the first file that could not be created - none is left then.
  int32_t setFiles(const char* lines);

  // [realtime] Claims the opened files for a take; false when there are
  // none. Samples at or above `limit` are counted.
  bool begin(float limit);

  // [realtime] Claims the opened files like begin, for a take that starts
  // with trigger(); until then the rings keep the frames of the last seconds.
  bool arm(float limit);

  // [realtime] Adds `frames` frames to what an armed take keeps.
  void keep(const TakeSource sources[kMaxBuses], uint32_t frames);

  // [realtime] Starts an armed take: its first frame is `preRoll` frames, at
  // most half the ring, before the next one that is written. Frames of before
  // it was armed are silence.
  void trigger(int64_t preRoll);

  // [realtime] Appends `frames` frames of every bus, or of none: without
  // room the frames are dropped, and silence takes their place in the files.
  // With `wait`, offline, it waits for room instead.
  void write(const TakeSource sources[kMaxBuses], uint32_t frames, bool wait);

  // [realtime] Ends the take that began at the sample position `first` with
  // one of AUD_FILE_TAKE_*: the files are closed, or deleted when it was
  // cancelled or armed and never triggered.
  void end(int32_t status, int64_t first);

  // [realtime] Whether a file could not be written; the take ends as failed.
  bool failed() const { return failed_.load(std::memory_order_relaxed); }

  // [realtime] Takes the report once the files are closed.
  bool collect(TakeReport* report);

  // [control, offline] Waits until the files of an ended take are closed.
  void waitClosed();

  // [tests] Holds the writer thread before it empties the rings.
  void hold(bool held);

  // [tests] Whether the writer thread took all that was written.
  bool isDrained() const {
    return read_.load(std::memory_order_acquire) ==
           written_.load(std::memory_order_acquire);
  }

  // The frames a ring holds.
  int64_t capacity() const { return capacity_; }

 private:
  enum Phase : int32_t { kIdle, kOpening, kReady, kArmed, kRunning, kEnding, kClosed };

  // Frames that found no room, before the ring position `at`.
  struct Gap {
    int64_t at = 0;
    int64_t frames = 0;
  };

  bool claim(Phase phase, float limit);
  void fill(const TakeSource sources[kMaxBuses], int64_t at, uint32_t frames);
  int32_t open();
  void abortFiles();
  void run();
  void drain();
  void writeFrames(int64_t slot, int64_t frames);
  void writeSilence(int64_t frames);
  void writeBus(uint32_t bus, const float* const* channels, int64_t frames);
  void close();

  std::atomic<int32_t> phase_{kIdle};

  // Set by the control thread before `ready`.
  Layout layout_;
  std::vector<std::string> paths_;
  std::vector<float> rings_[kMaxBuses];
  int64_t capacity_ = 0;
  AudFileWriter* writers_[kMaxBuses] = {};

  // Set by the audio thread before `ending`.
  float limit_ = 1;
  int64_t pendingGap_ = 0;
  int64_t lastWake_ = 0;
  int32_t endStatus_ = AUD_FILE_TAKE_COMPLETE;
  int64_t first_ = 0;
  // Whether the files are deleted.
  bool discarded_ = false;

  // The ring positions; one pair for all buses, which move together.
  alignas(64) std::atomic<int64_t> written_{0};
  alignas(64) std::atomic<int64_t> read_{0};
  AudSpscQueue<Gap> gaps_{64};
  std::atomic<bool> failed_{false};

  // Of the writer thread until `closed`.
  Gap nextGap_;
  bool hasGap_ = false;
  TakeReport report_;
  std::vector<float> silence_;

  AudSemaphore wake_;
  std::atomic<bool> quit_{false};
  std::atomic<bool> held_{false};
  std::thread writer_;
};

}  // namespace aud_file

#endif  // AUD_FILE_TAKE_HPP
