// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include "aud_file_take.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <new>
#include <system_error>

#if defined(__has_feature)
#if __has_feature(realtime_sanitizer)
#include <sanitizer/rtsan_interface.h>
#define AUD_FILE_RTSAN 1
#endif
#endif

namespace aud_file {

namespace {

// The files of a take: 24 bit without dither. A device too slow for eight
// buses shows dropped frames; a lower level then costs a few percent of
// space.
constexpr int32_t kBitsPerSample = 24;
constexpr int32_t kCompression = 5;

// The frames of silence written at once.
constexpr int64_t kSilenceFrames = 4096;

// The control thread and an offline render, which may wait, sleep between
// two looks at the writer thread.
void pause() {
#if AUD_FILE_RTSAN
  __rtsan::ScopedDisabler disabler;
#endif
  std::this_thread::sleep_for(std::chrono::microseconds(100));
}

// The lines of `text`, without the empty ones at its end.
std::vector<std::string> linesOf(const char* text) {
  std::vector<std::string> lines;
  const char* begin = text;
  for (;;) {
    const char* end = std::strchr(begin, '\n');
    if (end == nullptr) {
      lines.emplace_back(begin);
      break;
    }
    lines.emplace_back(begin, end);
    begin = end + 1;
  }
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  return lines;
}

bool sameLayout(const Take::Layout& a, const Take::Layout& b) {
  return a.sampleRate == b.sampleRate && a.maxFrames == b.maxFrames &&
         std::equal(a.channels, a.channels + kMaxBuses, b.channels);
}

}  // namespace

// ############################################################################
// Control thread

Take::Take() : silence_(kSilenceFrames, 0.0f) {}

Take::~Take() {
  const int32_t phase = phase_.load(std::memory_order_acquire);
  if (phase == kRunning || phase == kArmed) {
    end(AUD_FILE_TAKE_CUT, first_);
  }
  // A take that ends is finished by the thread before it leaves.
  held_.store(false, std::memory_order_release);
  quit_.store(true, std::memory_order_release);
  wake_.post();
  if (writer_.joinable()) writer_.join();
  abortFiles();
}

int32_t Take::prepare(const Layout& layout) {
  if (sameLayout(layout, layout_)) return AUD_OK;
  int32_t phase = kReady;
  const bool reopen =
      phase_.compare_exchange_strong(phase, kOpening, std::memory_order_acq_rel);
  layout_ = layout;
  if (!reopen) return AUD_OK;
  abortFiles();
  return open();
}

int32_t Take::setFiles(const char* lines) {
  if (lines == nullptr) return AUD_ERROR_INVALID_ARGUMENT;
  if (layout_.sampleRate <= 0) return AUD_ERROR_STATE;
  std::vector<std::string> paths = linesOf(lines);
  if (paths.size() > kMaxBuses) return AUD_ERROR_INVALID_ARGUMENT;
  for (size_t i = 0; i < paths.size(); ++i) {
    for (size_t j = 0; j < i; ++j) {
      if (!paths[i].empty() && paths[i] == paths[j]) {
        return AUD_ERROR_INVALID_ARGUMENT;
      }
    }
  }
  int32_t phase = kIdle;
  if (!phase_.compare_exchange_strong(phase, kOpening,
                                      std::memory_order_acq_rel)) {
    phase = kReady;
    if (!phase_.compare_exchange_strong(phase, kOpening,
                                        std::memory_order_acq_rel)) {
      return AUD_ERROR_STATE;
    }
  }
  abortFiles();
  paths_ = std::move(paths);
  return open();
}

// Opens the files of `paths_` and leaves `ready`, or `idle` without any.
int32_t Take::open() {
  int32_t result = AUD_OK;
  capacity_ = std::max<int64_t>(
      static_cast<int64_t>(std::ceil(kRingSeconds * layout_.sampleRate)),
      int64_t{4} * layout_.maxFrames);
  bool any = false;
  try {
    for (uint32_t b = 0; b < kMaxBuses; ++b) {
      rings_[b] = std::vector<float>();
      if (b >= paths_.size() || paths_[b].empty()) continue;
      AudFileWriterConfig config{};
      config.struct_size = sizeof(AudFileWriterConfig);
      config.channels = static_cast<int32_t>(layout_.channels[b]);
      config.sample_rate = layout_.sampleRate;
      config.bits_per_sample = kBitsPerSample;
      config.dither = AUD_FILE_DITHER_NONE;
      config.compression = kCompression;
      writers_[b] = aud_file_writer_create(paths_[b].c_str(), &config, &result);
      if (writers_[b] == nullptr) break;
      rings_[b].resize(static_cast<size_t>(capacity_) * layout_.channels[b]);
      any = true;
    }
    if (result == AUD_OK && any && !writer_.joinable()) {
      writer_ = std::thread([this] { run(); });
    }
  } catch (const std::bad_alloc&) {
    result = AUD_ERROR_OUT_OF_MEMORY;
  } catch (const std::system_error&) {
    result = AUD_ERROR_FAILED;
  }
  if (result != AUD_OK) abortFiles();
  report_ = TakeReport();
  hasGap_ = false;
  written_.store(0, std::memory_order_relaxed);
  read_.store(0, std::memory_order_relaxed);
  failed_.store(false, std::memory_order_relaxed);
  phase_.store(result == AUD_OK && any ? kReady : kIdle,
               std::memory_order_release);
  return result;
}

void Take::abortFiles() {
  for (AudFileWriter*& writer : writers_) {
    aud_file_writer_abort(writer);
    writer = nullptr;
  }
}

void Take::waitClosed() {
  while (phase_.load(std::memory_order_acquire) == kEnding) {
    pause();
  }
}

void Take::hold(bool held) {
  held_.store(held, std::memory_order_release);
  wake_.post();
}

// ############################################################################
// Audio thread

bool Take::begin(float limit) { return claim(kRunning, limit); }

bool Take::arm(float limit) {
  if (!claim(kArmed, limit)) return false;
  // The rings are new and hold zeros: a whole ring of silence came before.
  written_.store(capacity_, std::memory_order_relaxed);
  return true;
}

bool Take::claim(Phase next, float limit) {
  int32_t phase = kReady;
  // The writer thread reads the limit only once frames are there or the take
  // ends, so it may follow the phase.
  if (!phase_.compare_exchange_strong(phase, next,
                                      std::memory_order_acq_rel)) {
    return false;
  }
  limit_ = limit;
  pendingGap_ = 0;
  lastWake_ = 0;
  first_ = 0;
  return true;
}

void Take::keep(const TakeSource sources[kMaxBuses], uint32_t frames) {
  const int64_t at = written_.load(std::memory_order_relaxed);
  fill(sources, at, frames);
  written_.store(at + frames, std::memory_order_release);
}

void Take::trigger(int64_t preRoll) {
  const int64_t at = written_.load(std::memory_order_relaxed);
  lastWake_ = at;
  read_.store(at - preRoll, std::memory_order_relaxed);
  // From here on the read end is the writer thread's.
  phase_.store(kRunning, std::memory_order_release);
}

void Take::write(const TakeSource sources[kMaxBuses], uint32_t frames,
                 bool wait) {
  const int64_t at = written_.load(std::memory_order_relaxed);
  const auto hasRoom = [&] {
    return at + frames - read_.load(std::memory_order_acquire) <= capacity_;
  };
  while (wait && !hasRoom()) {
    wake_.post();
    pause();
  }
  if (!hasRoom() ||
      (pendingGap_ > 0 && !gaps_.push(Gap{at, pendingGap_}))) {
    pendingGap_ += frames;
    return;
  }
  pendingGap_ = 0;
  fill(sources, at, frames);
  written_.store(at + frames, std::memory_order_release);
  if (at + frames - lastWake_ >= capacity_ / 4) {
    lastWake_ = at + frames;
    wake_.post();
  }
}

// Copies the frames, behind their gains, to the ring position `at`.
void Take::fill(const TakeSource sources[kMaxBuses], int64_t at,
                uint32_t frames) {
  const int64_t slot = at % capacity_;
  const uint32_t head =
      static_cast<uint32_t>(std::min<int64_t>(frames, capacity_ - slot));
  for (uint32_t b = 0; b < kMaxBuses; ++b) {
    if (rings_[b].empty()) continue;
    const TakeSource& source = sources[b];
    for (uint32_t c = 0; c < layout_.channels[b]; ++c) {
      float* ring = rings_[b].data() + int64_t{c} * capacity_;
      const float* input = source.channels[c];
      for (uint32_t f = 0; f < frames; ++f) {
        const float gain = source.gains != nullptr ? source.gains[f] : source.gain;
        ring[f < head ? slot + f : int64_t{f} - head] = input[f] * gain;
      }
    }
  }
}

void Take::end(int32_t status, int64_t first) {
  discarded_ = status == AUD_FILE_TAKE_CANCELLED ||
               phase_.load(std::memory_order_relaxed) == kArmed;
  endStatus_ = status;
  first_ = first;
  phase_.store(kEnding, std::memory_order_release);
  wake_.post();
}

bool Take::collect(TakeReport* report) {
  if (phase_.load(std::memory_order_acquire) != kClosed) return false;
  *report = report_;
  phase_.store(kIdle, std::memory_order_release);
  return true;
}

// ############################################################################
// Writer thread

void Take::run() {
  for (;;) {
    wake_.wait();
    if (held_.load(std::memory_order_acquire)) continue;
    // Read before the phase: whoever quits has ended the take first.
    const bool quit = quit_.load(std::memory_order_acquire);
    const int32_t phase = phase_.load(std::memory_order_acquire);
    if (phase == kRunning) drain();
    if (phase == kEnding) close();
    if (quit) return;
  }
}

// Writes what the rings hold.
void Take::drain() {
  const int64_t end = written_.load(std::memory_order_acquire);
  int64_t at = read_.load(std::memory_order_relaxed);
  for (;;) {
    // A gap was queued before the frames behind it were published.
    while (hasGap_ || (hasGap_ = gaps_.pop(nextGap_))) {
      if (nextGap_.at > at) break;
      report_.dropped += nextGap_.frames;
      writeSilence(nextGap_.frames);
      hasGap_ = false;
    }
    if (at == end) return;
    const int64_t slot = at % capacity_;
    int64_t frames = std::min(end - at, capacity_ - slot);
    if (hasGap_) frames = std::min(frames, nextGap_.at - at);
    writeFrames(slot, frames);
    at += frames;
    read_.store(at, std::memory_order_release);
  }
}

void Take::writeFrames(int64_t slot, int64_t frames) {
  for (uint32_t b = 0; b < kMaxBuses; ++b) {
    if (writers_[b] == nullptr) continue;
    const float* channels[kMaxChannels];
    TakeBus& bus = report_.buses[b];
    for (uint32_t c = 0; c < layout_.channels[b]; ++c) {
      channels[c] = rings_[b].data() + int64_t{c} * capacity_ + slot;
      for (int64_t f = 0; f < frames; ++f) {
        const float level = std::fabs(channels[c][f]);
        if (level > bus.peak) bus.peak = level;
        if (level >= limit_) bus.clipped += 1;
      }
    }
    writeBus(b, channels, frames);
  }
  report_.frames += frames;
}

void Take::writeSilence(int64_t frames) {
  report_.frames += frames;
  const float* channels[kMaxChannels];
  std::fill(channels, channels + kMaxChannels, silence_.data());
  while (frames > 0) {
    const int64_t n = std::min(frames, kSilenceFrames);
    for (uint32_t b = 0; b < kMaxBuses; ++b) {
      if (writers_[b] != nullptr) writeBus(b, channels, n);
    }
    frames -= n;
  }
}

// A file that failed takes no more; the others go on until the audio thread
// ends the take.
void Take::writeBus(uint32_t bus, const float* const* channels,
                    int64_t frames) {
  if (aud_file_writer_write(writers_[bus], channels, frames) != AUD_OK) {
    failed_.store(true, std::memory_order_relaxed);
  }
}

// Finishes the take: the rest of the rings, the files, the report.
void Take::close() {
  if (discarded_) {
    abortFiles();
    report_ = TakeReport();
    while (gaps_.pop(nextGap_)) {
    }
  } else {
    drain();
    if (pendingGap_ > 0) {
      report_.dropped += pendingGap_;
      writeSilence(pendingGap_);
    }
    for (uint32_t b = 0; b < kMaxBuses; ++b) {
      if (writers_[b] == nullptr) continue;
      report_.buses[b].recorded = true;
      if (aud_file_writer_finish(writers_[b], nullptr) != AUD_OK) {
        failed_.store(true, std::memory_order_relaxed);
      }
      writers_[b] = nullptr;
    }
  }
  report_.first = first_;
  report_.status = endStatus_;
  if (!discarded_) {
    if (failed_.load(std::memory_order_relaxed)) {
      report_.status = AUD_FILE_TAKE_FAILED;
    } else if (endStatus_ == AUD_FILE_TAKE_COMPLETE && report_.dropped > 0) {
      report_.status = AUD_FILE_TAKE_OVERRUN;
    }
  }
  phase_.store(kClosed, std::memory_order_release);
}

}  // namespace aud_file
