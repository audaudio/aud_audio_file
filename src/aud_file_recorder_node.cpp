// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

#include "aud_file_recorder_node.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aud_file {

namespace {

// 2: /arm.
constexpr uint32_t kVersion = 2;

// The thresholds of /arm in dBFS, and its longest pre-roll in seconds.
constexpr float kMinThreshold = -60;
constexpr float kMaxThreshold = -12;
constexpr double kMaxPreRollSeconds = 0.5;

// An armed recorder is ready once the level was this much below the
// threshold for this long. A single sample says nothing: every tone passes
// through zero.
constexpr float kReadyDb = 6;
constexpr double kReadySeconds = 0.05;

// The end of a take without a length.
constexpr int64_t kNoEnd = INT64_MAX;

// Positions, lengths and shifts beyond it are refused, so that sums of them
// never overflow; at 384 kHz it is seven centuries.
constexpr int64_t kMaxPosition = int64_t{1} << 53;

const char* const kBusPaths[kMaxBuses] = {"/bus0", "/bus1", "/bus2", "/bus3",
                                          "/bus4", "/bus5", "/bus6", "/bus7"};

float gainOf(float db) { return std::pow(10.0f, db / 20.0f); }

// Reads the integers of a message, those left out as 0; false for another
// type, more than `count` or a value out of range.
bool integersOf(const AudMessageArg* args, uint32_t numArgs, int64_t* values,
                uint32_t count) {
  std::fill(values, values + count, 0);
  if (numArgs > count) return false;
  for (uint32_t i = 0; i < numArgs; ++i) {
    const AudMessageArg& arg = args[i];
    if (arg.type == AUD_ARG_INT32) {
      values[i] = arg.value.i;
    } else if (arg.type == AUD_ARG_INT64) {
      values[i] = arg.value.h;
    } else {
      return false;
    }
    if (values[i] > kMaxPosition || values[i] < -kMaxPosition) return false;
  }
  return true;
}

AudMessageArg argOf(uint32_t type) {
  AudMessageArg arg{};
  arg.struct_size = sizeof(AudMessageArg);
  arg.type = type;
  return arg;
}

AudMessageArg int32Of(int32_t value) {
  AudMessageArg arg = argOf(AUD_ARG_INT32);
  arg.value.i = value;
  return arg;
}

AudMessageArg int64Of(int64_t value) {
  AudMessageArg arg = argOf(AUD_ARG_INT64);
  arg.value.h = value;
  return arg;
}

AudMessageArg floatOf(float value) {
  AudMessageArg arg = argOf(AUD_ARG_FLOAT);
  arg.value.f = value;
  return arg;
}

AudMessageArg stringOf(const char* value) {
  AudMessageArg arg = argOf(AUD_ARG_STRING);
  arg.value.s = value;
  return arg;
}

}  // namespace

// ############################################################################
// Control thread

RecorderNode::RecorderNode(const AudNodeDescriptor* descriptor,
                           const AudHostApi* host)
    : AudNodeBase(descriptor->num_params), host_(host) {
  for (uint32_t i = 0; i < descriptor->num_params; ++i) {
    setParam(i, descriptor->params[i].default_value);
  }
}

RecorderNode::~RecorderNode() { end(AUD_FILE_TAKE_CUT); }

int32_t RecorderNode::prepare(const AudPrepareInfo& info) {
  end(AUD_FILE_TAKE_CUT);
  take_.waitClosed();
  AudNodeBase::prepare(info);
  sampleRate_ = info.sample_rate;
  numBuses_ = std::min(info.num_input_buses, kMaxBuses);
  gains_.assign(size_t{kMaxBuses} * info.max_frames, 0.0f);
  Take::Layout layout;
  layout.sampleRate = info.sample_rate;
  layout.maxFrames = info.max_frames;
  for (uint32_t b = 0; b < numBuses_; ++b) {
    layout.channels[b] = info.input_channels[b];
  }
  return take_.prepare(layout);
}

int32_t RecorderNode::setString(uint32_t key, const char* value) {
  if (key != AUD_FILE_RECORDER_KEY_FILES) return AUD_ERROR_INVALID_ARGUMENT;
  return take_.setFiles(value);
}

// ############################################################################
// Audio thread

void RecorderNode::reset(uint32_t reason) {
  if (reason == AUD_RESET_PREPARE || reason == AUD_RESET_RECOVERY) {
    end(AUD_FILE_TAKE_CUT);
  }
}

void RecorderNode::process(const AudProcessContext& context) {
  now_ = context.sample_position;
  offline_ = (context.flags & AUD_PROCESS_OFFLINE) != 0;
  if (now_ != expected_) end(AUD_FILE_TAKE_CUT);
  if (take_.failed()) end(AUD_FILE_TAKE_FAILED);
  AudNodeBase::process(context);
  expected_ = context.sample_position + context.frames;
  // Offline the report belongs to the block that ended the take.
  if (offline_) take_.waitClosed();
  if (take_.collect(&report_)) {
    closing_ = false;
    answer_ = kReport;
    sendAnswer();
  }
}

void RecorderNode::renderRange(const AudProcessContext& context,
                               uint32_t offset, uint32_t frames) {
  const int64_t begin = now_;
  now_ += frames;
  if (mode_ == kWaiting && first_ < now_) {
    // A start that has passed is here; the length counts from here too.
    first_ = std::max(first_, begin);
    if (frames_ > 0) until_ = std::min(until_, first_ + frames_);
    mode_ = kRecording;
  }
  if (mode_ != kArmed && mode_ != kRecording) return;
  TakeSource sources[kMaxBuses];
  for (uint32_t b = 0; b < numBuses_; ++b) {
    const AudAudioBus& bus = context.inputs[b];
    for (uint32_t c = 0; c < std::min(bus.num_channels, kMaxChannels); ++c) {
      sources[b].channels[c] = bus.channels[c] + offset;
    }
    sources[b].gains = gainsOf(b, frames, &sources[b].gain);
  }
  int64_t from = std::max(first_, begin);
  if (mode_ == kArmed) {
    const uint32_t before = findTrigger(sources[triggerBus_], frames);
    take_.keep(sources, before);
    if (before == frames) return;
    take_.trigger(preRoll_);
    from = begin + before;
    first_ = from - preRoll_;
    until_ = first_ + frames_;
    triggered_ = true;
    mode_ = kRecording;
    sendTriggered();
  }
  const int64_t to = std::min(until_, now_);
  if (from < to) {
    const uint32_t skip = static_cast<uint32_t>(from - begin);
    for (uint32_t b = 0; b < numBuses_; ++b) {
      for (const float*& channel : sources[b].channels) {
        if (channel != nullptr) channel += skip;
      }
      if (sources[b].gains != nullptr) sources[b].gains += skip;
    }
    take_.write(sources, static_cast<uint32_t>(to - from), offline_);
  }
  if (now_ >= until_) end(AUD_FILE_TAKE_COMPLETE);
}

// The first frame of the range in which a channel reaches the threshold
// behind the trim, `frames` without one. Nothing is found before the level
// was low for a while: a tone that sounds already is not the one to come.
uint32_t RecorderNode::findTrigger(const TakeSource& source, uint32_t frames) {
  const float low = threshold_ * gainOf(-kReadyDb);
  const int64_t enough =
      static_cast<int64_t>(std::ceil(kReadySeconds * sampleRate_));
  for (uint32_t f = 0; f < frames; ++f) {
    const float gain = source.gains != nullptr ? source.gains[f] : source.gain;
    float level = 0;
    for (const float* channel : source.channels) {
      if (channel != nullptr) level = std::max(level, std::fabs(channel[f]));
    }
    level *= gain;
    if (quiet_ < enough) {
      quiet_ = level < low ? quiet_ + 1 : 0;
    } else if (level >= threshold_) {
      return f;
    }
  }
  return frames;
}

// The gains of a trim over the range: one for all, or NULL and `gains_`
// while it ramps.
const float* RecorderNode::gainsOf(uint32_t bus, uint32_t frames,
                                   float* gain) {
  const AudParamRamp& trim = ramp(AUD_FILE_RECORDER_PARAM_TRIM + bus);
  *gain = gainOf(trim.value());
  if (!trim.isRamping()) return nullptr;
  float* gains = gains_.data() + size_t{bus} * maxFrames();
  AudParamRamp moving = trim;
  for (uint32_t f = 0; f < frames; ++f) {
    gains[f] = gainOf(moving.value());
    moving.advance(1);
  }
  return gains;
}

void RecorderNode::end(int32_t status) {
  if (mode_ == kIdle) return;
  mode_ = kIdle;
  closing_ = true;
  take_.end(status, first_);
}

// ............................................................................
// Messages

void RecorderNode::handleEvent(const AudEvent& event) {
  const AudMessage* message = aud_event_message(&event);
  if (message == nullptr) return;
  const char* path = message->path;
  const bool arms = std::strcmp(path, "/arm") == 0;
  if (arms || std::strcmp(path, "/record") == 0) {
    const int32_t result = arms ? arm(*message) : record(*message);
    if (result == AUD_OK) return;
    errorPath_ = arms ? "/arm" : "/record";
    errorCode_ = result;
    answer_ = kError;
    sendAnswer();
  } else if (std::strcmp(path, "/stop") == 0) {
    stop(*message);
  } else if (std::strcmp(path, "/cancel") == 0) {
    end(AUD_FILE_TAKE_CANCELLED);
  } else if (std::strcmp(path, "/report") == 0) {
    // A take that runs or closes its files answers by itself.
    if (mode_ == kIdle && !closing_) sendAnswer();
    if (mode_ == kRecording && triggered_) sendTriggered();
  }
}

int32_t RecorderNode::record(const AudMessage& message) {
  int64_t values[3];
  if (message.num_args < 1 ||
      !integersOf(message.args, message.num_args, values, 3) ||
      values[1] < 0) {
    return AUD_ERROR_INVALID_ARGUMENT;
  }
  const float limit = gainOf(param(AUD_FILE_RECORDER_PARAM_LIMIT));
  if (mode_ != kIdle || !take_.begin(limit)) return AUD_ERROR_STATE;
  shift_ = values[2];
  first_ = values[0] + shift_;
  frames_ = values[1];
  until_ = kNoEnd;
  triggered_ = false;
  mode_ = kWaiting;
  return AUD_OK;
}

int32_t RecorderNode::arm(const AudMessage& message) {
  int64_t bus = 0;
  int64_t values[3];
  if (message.num_args < 4 || !integersOf(message.args, 1, &bus, 1) ||
      message.args[1].type != AUD_ARG_FLOAT ||
      !integersOf(message.args + 2, message.num_args - 2, values, 3)) {
    return AUD_ERROR_INVALID_ARGUMENT;
  }
  const float threshold = message.args[1].value.f;
  const int64_t preRoll = values[0];
  if (bus < 0 || bus >= numBuses_ ||
      !(threshold >= kMinThreshold && threshold <= kMaxThreshold) ||
      preRoll < 0 || preRoll > kMaxPreRollSeconds * sampleRate_ ||
      values[1] <= preRoll) {
    return AUD_ERROR_INVALID_ARGUMENT;
  }
  const float limit = gainOf(param(AUD_FILE_RECORDER_PARAM_LIMIT));
  if (mode_ != kIdle || !take_.arm(limit)) return AUD_ERROR_STATE;
  triggerBus_ = static_cast<uint32_t>(bus);
  threshold_ = gainOf(threshold);
  preRoll_ = preRoll;
  frames_ = values[1];
  shift_ = values[2];
  // Until the trigger tells the first frame.
  first_ = now_;
  quiet_ = 0;
  triggered_ = false;
  mode_ = kArmed;
  return AUD_OK;
}

void RecorderNode::stop(const AudMessage& message) {
  int64_t at = 0;
  if (mode_ == kIdle ||
      !integersOf(message.args, message.num_args, &at, 1)) {
    return;
  }
  // Nothing began that could end: the recorder is disarmed.
  if (mode_ == kArmed) return end(AUD_FILE_TAKE_CANCELLED);
  until_ = std::min(until_, message.num_args == 0 ? now_ : at + shift_);
  // Before the take began nothing is left of it; behind its last frame it
  // ends here.
  if (until_ <= (mode_ == kWaiting ? std::max(first_, now_) : now_)) {
    end(AUD_FILE_TAKE_COMPLETE);
  }
}

void RecorderNode::sendAnswer() {
  if (answer_ == kError) {
    const AudMessageArg args[] = {stringOf(errorPath_), int32Of(errorCode_)};
    send("/error", args, 2);
  }
  if (answer_ != kReport) return;
  for (uint32_t b = 0; b < kMaxBuses; ++b) {
    const TakeBus& bus = report_.buses[b];
    if (!bus.recorded) continue;
    const AudMessageArg args[] = {floatOf(bus.peak), int64Of(bus.clipped)};
    send(kBusPaths[b], args, 2);
  }
  const AudMessageArg args[] = {
      int64Of(report_.first - shift_), int64Of(report_.frames),
      int32Of(report_.status), int64Of(report_.dropped)};
  send("/finished", args, 4);
}

// The frame of the trigger is the first of the file plus the pre-roll.
void RecorderNode::sendTriggered() {
  const AudMessageArg arg = int64Of(first_ + preRoll_ - shift_);
  send("/triggered", &arg, 1);
}

void RecorderNode::send(const char* path, const AudMessageArg* args,
                        uint32_t count) {
  if (host_ == nullptr || host_->emit_message == nullptr) return;
  AudMessage message{};
  message.struct_size = sizeof(AudMessage);
  message.num_args = count;
  message.path = path;
  message.args = args;
  host_->emit_message(host_->host, this, &message);
}

// ############################################################################
// Descriptor

namespace {

constexpr AudBusDescriptor busOf(const char* id, const char* name) {
  return {sizeof(AudBusDescriptor), id, name, AUD_BUS_OPTIONAL, 1,
          kMaxChannels, 2};
}

constexpr AudParamDescriptor trimOf(const char* id, const char* name) {
  return {sizeof(AudParamDescriptor), id, name, "dB", 0, 60, 0,
          AUD_PARAM_AUTOMATABLE | AUD_PARAM_RAMPED, 0, 0};
}

}  // namespace

const AudNodeDescriptor& recorderDescriptor() {
  static const AudBusDescriptor inputs[kMaxBuses] = {
      busOf("in0", "Input 1"), busOf("in1", "Input 2"),
      busOf("in2", "Input 3"), busOf("in3", "Input 4"),
      busOf("in4", "Input 5"), busOf("in5", "Input 6"),
      busOf("in6", "Input 7"), busOf("in7", "Input 8"),
  };
  static const AudParamDescriptor params[] = {
      trimOf("trim0", "Trim 1"),
      trimOf("trim1", "Trim 2"),
      trimOf("trim2", "Trim 3"),
      trimOf("trim3", "Trim 4"),
      trimOf("trim4", "Trim 5"),
      trimOf("trim5", "Trim 6"),
      trimOf("trim6", "Trim 7"),
      trimOf("trim7", "Trim 8"),
      {sizeof(AudParamDescriptor), "limit", "Limit", "dB", -20, 0, 0, 0, 0, 0},
  };
  static const AudStringKeyDescriptor keys[] = {
      {sizeof(AudStringKeyDescriptor), AUD_FILE_RECORDER_KEY_FILES, "files",
       "Files"},
  };
  static const AudNodeVTable vtable = AudNodeVTableFor<RecorderNode>::vtable();
  static const AudNodeDescriptor descriptor = [] {
    AudNodeDescriptor d{};
    d.struct_size = sizeof(AudNodeDescriptor);
    d.abi_major = AUD_ABI_VERSION_MAJOR;
    d.abi_minor = AUD_ABI_VERSION_MINOR;
    d.version = kVersion;
    d.type_id = AUD_FILE_RECORDER_TYPE_ID;
    d.name = "Recorder";
    d.vendor = "Audanika";
    d.capabilities = AUD_NODE_CAP_VARIABLE_BLOCK | AUD_NODE_CAP_EVENTS |
                     AUD_NODE_CAP_STRINGS | AUD_NODE_CAP_MESSAGES;
    d.num_input_buses = kMaxBuses;
    d.input_buses = inputs;
    d.num_params = sizeof(params) / sizeof(params[0]);
    d.params = params;
    d.num_string_keys = 1;
    d.string_keys = keys;
    d.vtable = &vtable;
    return d;
  }();
  return descriptor;
}

}  // namespace aud_file
