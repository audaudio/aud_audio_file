// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The recorder as a node: it follows the messages of aud_audio_file.h on the
// audio thread, cuts the frames of a take out of the blocks, applies the
// trims and hands them to the Take, which writes the files.

#ifndef AUD_FILE_RECORDER_NODE_HPP
#define AUD_FILE_RECORDER_NODE_HPP

#include <cstdint>
#include <vector>

#include "aud_abi.h"
#include "aud_file_take.hpp"
#include "aud_node_base.hpp"

namespace aud_file {

class RecorderNode : public AudNodeBase {
 public:
  RecorderNode(const AudNodeDescriptor* descriptor, const AudHostApi* host);

  // [control] A take that runs ends as cut; its files stay.
  ~RecorderNode() override;

  int32_t prepare(const AudPrepareInfo& info) override;
  void reset(uint32_t reason) override;
  int32_t setString(uint32_t key, const char* value) override;

  // [realtime] Around the block of the base: notices a break of the clock,
  // sends the report of a take whose files are closed.
  void process(const AudProcessContext& context);

  // [tests] The take, to hold its writer thread.
  Take& take() { return take_; }

 protected:
  void renderRange(const AudProcessContext& context, uint32_t offset,
                   uint32_t frames) override;
  void handleEvent(const AudEvent& event) override;

 private:
  // What the audio thread does with the frames that arrive.
  enum Mode { kIdle, kWaiting, kArmed, kRecording };

  // What /report sends again.
  enum Answer { kNone, kError, kReport };

  int32_t record(const AudMessage& message);
  int32_t arm(const AudMessage& message);
  uint32_t findTrigger(const TakeSource& source, uint32_t frames);
  void sendTriggered();
  void stop(const AudMessage& message);
  void end(int32_t status);
  const float* gainsOf(uint32_t bus, uint32_t frames, float* gain);
  void sendAnswer();
  void send(const char* path, const AudMessageArg* args, uint32_t count);

  const AudHostApi* host_;
  Take take_;
  uint32_t numBuses_ = 0;
  double sampleRate_ = 0;
  // The gains of a trim that ramps, maxFrames per bus.
  std::vector<float> gains_;

  Mode mode_ = kIdle;
  // The sample position the audio thread is at inside the block.
  int64_t now_ = 0;
  // The position the next block has when the stream did not break.
  int64_t expected_ = 0;
  // The first frame of the take, the frame behind its last and how much
  // later than the engine played it a sound arrives.
  int64_t first_ = 0;
  int64_t until_ = 0;
  int64_t frames_ = 0;
  int64_t shift_ = 0;
  // The threshold of an armed take as a linear value on bus `triggerBus_`,
  // the frames before the trigger, and how many frames in a row were 6 dB
  // below it.
  uint32_t triggerBus_ = 0;
  float threshold_ = 0;
  int64_t preRoll_ = 0;
  int64_t quiet_ = 0;
  // Whether the take that runs was triggered.
  bool triggered_ = false;
  bool offline_ = false;
  // The take ended and its report is still to come.
  bool closing_ = false;

  Answer answer_ = kNone;
  const char* errorPath_ = "";
  int32_t errorCode_ = AUD_OK;
  TakeReport report_;
};

// The descriptor of the node type.
const AudNodeDescriptor& recorderDescriptor();

}  // namespace aud_file

#endif  // AUD_FILE_RECORDER_NODE_HPP
