// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// The native tests of the recorder on the graph engine, under its watchdog:
// the messages, the frames of a take, the trims, the reports and the takes
// the stream cuts.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <signal.h>
#include <sys/resource.h>
#endif

#include "aud_audio_graph.h"
#include "aud_file_recorder_node.hpp"
#include "aud_file_test_files.hpp"
#include "aud_test.hpp"

using namespace aud_test;

namespace {

constexpr double kRate = 48000;

// ............................................................................
// Messages

AudMessageArg intArg(int64_t value) {
  AudMessageArg arg{};
  arg.struct_size = sizeof(AudMessageArg);
  // Small numbers as int32, like a client that knows no other.
  if (value == static_cast<int32_t>(value)) {
    arg.type = AUD_ARG_INT32;
    arg.value.i = static_cast<int32_t>(value);
  } else {
    arg.type = AUD_ARG_INT64;
    arg.value.h = value;
  }
  return arg;
}

AudMessageArg floatArg(float value) {
  AudMessageArg arg{};
  arg.struct_size = sizeof(AudMessageArg);
  arg.type = AUD_ARG_FLOAT;
  arg.value.f = value;
  return arg;
}

// A message a node sent.
struct Answer {
  std::string path;
  std::vector<int64_t> integers;
  std::vector<float> floats;
  std::vector<std::string> strings;
};

Answer answerOf(const AudGraphMessage& message) {
  Answer answer;
  const uint8_t* at = message.data;
  answer.path = reinterpret_cast<const char*>(at);
  at += answer.path.size() + 1;
  for (uint32_t i = 0; i < message.num_args; ++i) {
    const uint8_t type = *at++;
    if (type == AUD_ARG_INT32) {
      int32_t value = 0;
      std::memcpy(&value, at, 4);
      answer.integers.push_back(value);
      at += 4;
    } else if (type == AUD_ARG_INT64) {
      int64_t value = 0;
      std::memcpy(&value, at, 8);
      answer.integers.push_back(value);
      at += 8;
    } else if (type == AUD_ARG_FLOAT) {
      float value = 0;
      std::memcpy(&value, at, 4);
      answer.floats.push_back(value);
      at += 4;
    } else {
      answer.strings.emplace_back(reinterpret_cast<const char*>(at));
      at += answer.strings.back().size() + 1;
    }
  }
  return answer;
}

// ............................................................................
// The engine

// A graph whose input buses run into a recorder. Every test ends without an
// allocation on the audio thread.
struct Rig {
  AudGraph* graph = nullptr;
  int32_t node = 0;
  uint32_t buses;
  uint32_t channels;
  uint32_t maxFrames;
  int64_t position = 0;
  std::vector<Answer> answers;
  uint64_t violationsBefore = aud_graph_watchdog_violations();

  explicit Rig(uint32_t numBuses = 1, uint32_t frames = 1000,
               uint32_t channelsPerBus = 1)
      : buses(numBuses), channels(channelsPerBus), maxFrames(frames) {
    const std::vector<uint32_t> widths(8, channels);
    const uint32_t output = 1;
    AudGraphConfig config{};
    config.struct_size = sizeof(AudGraphConfig);
    config.sample_rate = kRate;
    config.max_frames = frames;
    config.num_input_buses = buses;
    config.input_channels = widths.data();
    config.num_output_buses = 1;
    config.output_channels = &output;
    graph = aud_graph_create(&config);
    AUD_CHECK(aud_audio_file_register(aud_graph_host_api(graph)) == AUD_OK);
    AudNodeConfig format{};
    format.struct_size = sizeof(AudNodeConfig);
    format.num_input_buses = 8;
    format.input_channels = widths.data();
    node = aud_graph_create_node(graph, AUD_FILE_RECORDER_TYPE_ID, &format);
    AUD_CHECK(node > 0);
    AUD_CHECK(aud_graph_begin(graph) == AUD_OK);
    for (uint32_t b = 0; b < buses; ++b) {
      AUD_CHECK(aud_graph_connect(graph, AUD_GRAPH_NODE, b, node, b, 0) ==
                AUD_OK);
    }
    AUD_CHECK(aud_graph_commit(graph) > 0);
    AUD_CHECK(aud_graph_start(graph) == AUD_OK);
  }

  ~Rig() {
    AUD_CHECK(aud_graph_watchdog_violations() - violationsBefore == 0);
    aud_graph_destroy(graph);
  }

  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;

  int32_t files(const std::string& lines) {
    return aud_graph_set_string(graph, node, AUD_FILE_RECORDER_KEY_FILES,
                                lines.c_str());
  }

  int32_t send(const char* path, std::vector<AudMessageArg> args = {}) {
    AudMessage message{};
    message.struct_size = sizeof(AudMessage);
    message.num_args = static_cast<uint32_t>(args.size());
    message.path = path;
    message.args = args.data();
    return aud_graph_send_message(graph, node, &message, nullptr, 0);
  }

  void param(uint32_t index, float value, uint32_t ramp = 0) {
    AUD_CHECK(aud_graph_set_param(graph, node, index, value, ramp) == AUD_OK);
  }

  // Renders one block of `input` - a vector per bus - from its frame `from`
  // on into every channel, silence without it.
  void block(const Channels* input, size_t from, uint32_t frames,
             uint32_t flags = 0) {
    std::vector<std::vector<float>> data(buses, std::vector<float>(frames));
    std::vector<std::vector<float*>> pointers(buses);
    std::vector<AudAudioBus> inputs;
    for (uint32_t b = 0; b < buses; ++b) {
      if (input != nullptr) {
        std::copy_n((*input)[b].begin() + static_cast<std::ptrdiff_t>(from),
                    frames, data[b].begin());
      }
      pointers[b].assign(channels, data[b].data());
      inputs.push_back({sizeof(AudAudioBus), channels, pointers[b].data()});
    }
    std::vector<float> out(frames);
    float* outPointer = out.data();
    const AudAudioBus output{sizeof(AudAudioBus), 1, &outPointer};
    AudStreamTime time{};
    time.struct_size = sizeof(AudStreamTime);
    time.frames = frames;
    time.sample_rate = kRate;
    time.sample_position = position;
    AudRenderRequest request{};
    request.struct_size = sizeof(AudRenderRequest);
    request.frames = frames;
    request.num_input_buses = buses;
    request.inputs = inputs.data();
    request.num_output_buses = 1;
    request.outputs = &output;
    request.time = &time;
    AudHostRenderRequest host{};
    host.struct_size = sizeof(AudHostRenderRequest);
    host.flags = flags;
    host.request = &request;
    AUD_CHECK(aud_graph_render_host(graph, &host) == AUD_OK);
    position += frames;
    take();
  }

  // Renders the whole of `input` in blocks of `size` frames.
  void play(const Channels& input, uint32_t size, uint32_t flags = 0) {
    for (size_t at = 0; at < input[0].size(); at += size) {
      block(&input, at,
            static_cast<uint32_t>(std::min<size_t>(size, input[0].size() - at)),
            flags);
    }
  }

  void take() {
    AudGraphMessage message{};
    message.struct_size = sizeof(AudGraphMessage);
    while (aud_graph_take_messages(graph, &message, 1) == 1) {
      answers.push_back(answerOf(message));
    }
  }

  // The first answer with `path`, rendering until it comes, and those before
  // it forgotten.
  Answer next(const std::string& path) {
    for (int i = 0; i < 4000; ++i) {
      for (size_t a = 0; a < answers.size(); ++a) {
        if (answers[a].path != path) continue;
        const Answer found = answers[a];
        answers.erase(answers.begin(),
                      answers.begin() + static_cast<std::ptrdiff_t>(a) + 1);
        return found;
      }
      block(nullptr, 0, 64);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    AUD_CHECK(!"the answer came");
    return Answer{path, {0, 0, 0, 0}, {0, 0}, {""}};
  }

  // Checks the end of a take.
  void finished(int64_t start, int64_t frames, int32_t status,
                int64_t dropped = 0) {
    const Answer end = next("/finished");
    AUD_CHECK(end.integers.size() == 4);
    AUD_CHECK_NEAR(double(end.integers[0]), double(start), 0);
    AUD_CHECK_NEAR(double(end.integers[1]), double(frames), 0);
    AUD_CHECK_NEAR(double(end.integers[2]), double(status), 0);
    AUD_CHECK_NEAR(double(end.integers[3]), double(dropped), 0);
  }
};

// A ramp of `frames` frames whose value names its frame, exact in 24 bit.
std::vector<float> ramp(int64_t frames, int64_t from = 0) {
  std::vector<float> samples(static_cast<size_t>(frames));
  for (int64_t i = 0; i < frames; ++i) {
    samples[static_cast<size_t>(i)] =
        static_cast<float>(from + i) / 8388608.0f;
  }
  return samples;
}

std::vector<float> part(const std::vector<float>& samples, int64_t from,
                        int64_t frames) {
  return std::vector<float>(samples.begin() + from,
                            samples.begin() + from + frames);
}

std::vector<float> fileOf(const std::string& path) {
  const Channels channels = readAll(path);
  return channels.empty() ? std::vector<float>() : channels[0];
}

}  // namespace

// ############################################################################
// Registration

AUD_TEST(recorder_registers_with_an_engine_once) {
  Rig rig;
  const AudHostApi* host = aud_graph_host_api(rig.graph);
  AUD_CHECK(aud_audio_file_register(host) == AUD_ERROR_DUPLICATE_TYPE);
  AUD_CHECK(aud_audio_file_register(nullptr) == AUD_ERROR_INVALID_ARGUMENT);
  AudHostApi other = *host;
  other.register_node_type = nullptr;
  AUD_CHECK(aud_audio_file_register(&other) == AUD_ERROR_INVALID_ARGUMENT);
  other = *host;
  other.abi_major = 1;
  AUD_CHECK(aud_audio_file_register(&other) == AUD_ERROR_ABI_MAJOR);
  other = *host;
  other.struct_size = 64;
  AUD_CHECK(aud_audio_file_register(&other) == AUD_ERROR_ABI_MINOR);
  const AudNodeDescriptor* d =
      aud_graph_node_type_by_id(rig.graph, AUD_FILE_RECORDER_TYPE_ID);
  AUD_CHECK(d != nullptr && d->num_input_buses == AUD_FILE_RECORDER_BUSES);
  AUD_CHECK(d->num_output_buses == 0 && d->num_params == 9);
  AUD_CHECK(std::string(d->params[AUD_FILE_RECORDER_PARAM_LIMIT].id) ==
            "limit");
  AUD_CHECK(aud_graph_set_string(rig.graph, rig.node, 7, "") ==
            AUD_ERROR_INVALID_ARGUMENT);
}

AUD_TEST(recorder_renders_without_a_connection_and_without_an_engine) {
  Rig rig(1);
  AUD_CHECK(aud_graph_begin(rig.graph) == AUD_OK);
  AUD_CHECK(aud_graph_disconnect(rig.graph, AUD_GRAPH_NODE, 0, rig.node, 0) ==
            AUD_OK);
  AUD_CHECK(aud_graph_commit(rig.graph) > 0);
  const std::string path = pathOf("unconnected.flac");
  AUD_CHECK(rig.files(path) == AUD_OK);
  rig.send("/record", {intArg(4800), intArg(1000)});
  for (int i = 0; i < 20; ++i) rig.block(nullptr, 0, 480);
  rig.finished(4800, 1000, AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(fileOf(path) == std::vector<float>(1000, 0.0f));
  // Without a host nobody hears the answer.
  const AudNodeDescriptor& d = aud_file::recorderDescriptor();
  void* node = d.vtable->create(&d, nullptr);
  AudMessage message{};
  message.struct_size = sizeof(AudMessage);
  message.path = "/record";
  const AudEvent events[] = {aud_event_message_make(&message, 0, 0),
                             aud_event_ump(nullptr, 0, 0, 0)};
  AudProcessContext context{};
  context.struct_size = sizeof(AudProcessContext);
  context.frames = 64;
  context.num_events = 2;
  context.events = events;
  d.vtable->process(node, &context);
  d.vtable->destroy(node);
}

// ############################################################################
// The frames of a take

AUD_TEST(recorder_puts_a_frame_of_the_input_at_its_place_in_the_file) {
  const std::string path = pathOf("place.flac");
  const std::vector<float> input = ramp(30000);
  for (const uint32_t size : {64u, 256u, 1000u}) {
    // From the start of a block, from the middle of one, over a border.
    for (const int64_t start : {0, 1000, 5123}) {
      for (const int64_t frames : {1, 63, 1000, 12345}) {
        for (const int64_t shift : {0, 777}) {
          Rig rig;
          AUD_CHECK(rig.files(path) == AUD_OK);
          rig.send("/record", {intArg(start), intArg(frames), intArg(shift)});
          rig.play({input}, size);
          rig.finished(start, frames, AUD_FILE_TAKE_COMPLETE);
          AUD_CHECK(fileOf(path) == part(input, start + shift, frames));
        }
      }
    }
  }
}

AUD_TEST(recorder_stops_at_a_frame_or_now) {
  const std::string path = pathOf("stop.flac");
  const std::vector<float> input = ramp(20000);
  {
    Rig rig;
    rig.files(path);
    rig.send("/record", {intArg(1000), intArg(0), intArg(100)});
    rig.send("/stop", {intArg(8001)});
    rig.play({input}, 480);
    rig.finished(1000, 7001, AUD_FILE_TAKE_COMPLETE);
    AUD_CHECK(fileOf(path) == part(input, 1100, 7001));
  }
  {
    // Behind the end of the take the stop changes nothing.
    Rig rig;
    rig.files(path);
    rig.send("/record", {intArg(0), intArg(5000)});
    rig.send("/stop", {intArg(9000)});
    rig.play({input}, 480);
    rig.finished(0, 5000, AUD_FILE_TAKE_COMPLETE);
  }
  const Channels channels = {input};
  for (const bool now : {true, false}) {
    // Now, or at a frame that is gone: the take ends where it is.
    Rig rig;
    rig.files(path);
    rig.send("/record", {intArg(0)});
    for (size_t at = 0; at < 4800; at += 480) rig.block(&channels, at, 480);
    rig.send("/stop", now ? std::vector<AudMessageArg>{}
                          : std::vector<AudMessageArg>{intArg(100)});
    rig.finished(0, 4800, AUD_FILE_TAKE_COMPLETE);
    AUD_CHECK(fileOf(path) == part(input, 0, 4800));
  }
  {
    // Before the take began: nothing is recorded, and the file says so.
    Rig rig;
    rig.files(path);
    rig.send("/record", {intArg(5000)});
    rig.send("/stop");
    rig.play({input}, 480);
    rig.finished(5000, 0, AUD_FILE_TAKE_COMPLETE);
    AUD_CHECK(readAll(path).size() == 1 && fileOf(path).empty());
    // A stop without a take says nothing.
    rig.send("/stop");
    rig.send("/cancel");
    rig.block(nullptr, 0, 64);
    AUD_CHECK(rig.answers.empty());
  }
}

AUD_TEST(recorder_starts_now_when_the_start_has_passed) {
  const std::string path = pathOf("late.flac");
  const std::vector<float> input = ramp(20000);
  Rig rig;
  rig.files(path);
  const Channels channels = {input};
  for (size_t at = 0; at < 4800; at += 480) rig.block(&channels, at, 480);
  rig.send("/record", {intArg(100), intArg(2000)});
  for (size_t at = 4800; at < 9600; at += 480) rig.block(&channels, at, 480);
  rig.finished(4800, 2000, AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(fileOf(path) == part(input, 4800, 2000));
}

AUD_TEST(recorder_writes_eight_buses_of_one_length) {
  Rig rig(8, 512, 2);
  std::string files;
  Channels input;
  for (int b = 0; b < 8; ++b) {
    // The third bus is left out.
    if (b != 2) files += pathOf("bus" + std::to_string(b) + ".flac");
    files += "\n";
    input.push_back(ramp(60000, b * 1000));
  }
  AUD_CHECK(rig.files(files) == AUD_OK);
  rig.send("/record", {intArg(333), intArg(50000)});
  rig.play(input, 512);
  for (int b = 0; b < 8; ++b) {
    if (b == 2) continue;
    const Answer bus = rig.next("/bus" + std::to_string(b));
    AUD_CHECK(bus.floats.size() == 1 && bus.integers.size() == 1);
    AUD_CHECK(bus.floats[0] == input[b][50332] && bus.integers[0] == 0);
    const Channels file = readAll(pathOf("bus" + std::to_string(b) + ".flac"));
    AUD_CHECK(file.size() == 2);
    for (const auto& channel : file) {
      AUD_CHECK(channel == part(input[b], 333, 50000));
    }
  }
  rig.finished(333, 50000, AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(!exists(pathOf("bus2.flac")));
}

// ############################################################################
// Levels

AUD_TEST(recorder_trims_in_front_of_the_file_and_the_peak) {
  const std::string path = pathOf("trim.flac");
  Rig rig;
  rig.files(path);
  rig.param(AUD_FILE_RECORDER_PARAM_TRIM, 20);
  rig.param(AUD_FILE_RECORDER_PARAM_LIMIT, -6);
  rig.send("/record", {intArg(0), intArg(4000)});
  std::vector<float> input(4000, 0.01f);
  input[1000] = -0.06f;
  input[2000] = 0.05f;
  rig.play({input}, 500);
  const Answer bus = rig.next("/bus0");
  AUD_CHECK_NEAR(bus.floats[0], 0.6, 1e-6);
  AUD_CHECK(bus.integers[0] == 1);
  rig.finished(0, 4000, AUD_FILE_TAKE_COMPLETE);
  const std::vector<float> file = fileOf(path);
  AUD_CHECK_NEAR(file[0], 0.1, 1e-6);
  AUD_CHECK_NEAR(file[1000], -0.6, 1e-6);
}

AUD_TEST(recorder_ramps_the_trim_frame_by_frame) {
  const std::string path = pathOf("trim_ramp.flac");
  Rig rig;
  rig.files(path);
  // Starts inside the ramp and inside a block.
  rig.send("/record", {intArg(100), intArg(4000)});
  rig.param(AUD_FILE_RECORDER_PARAM_TRIM, 20, 2000);
  rig.play({std::vector<float>(5000, 0.05f)}, 700);
  rig.finished(100, 4000, AUD_FILE_TAKE_COMPLETE);
  const std::vector<float> file = fileOf(path);
  for (const int f : {0, 1, 599, 600, 1000, 1899, 1900, 3999}) {
    const double db = std::min(20.0, 0.01 * (f + 100));
    AUD_CHECK_NEAR(file[f], 0.05 * std::pow(10, db / 20), 1e-5);
  }
}

// ############################################################################
// Answers

AUD_TEST(recorder_refuses_a_take_it_cannot_start) {
  const std::string path = pathOf("refused.flac");
  Rig rig;
  const auto refused = [&](std::vector<AudMessageArg> args, int32_t code) {
    rig.send("/record", std::move(args));
    const Answer error = rig.next("/error");
    AUD_CHECK(error.strings.size() == 1 && error.strings[0] == "/record");
    AUD_CHECK(error.integers.size() == 1 && error.integers[0] == code);
  };
  // Nothing was sent yet that could be repeated.
  rig.send("/report");
  rig.send("/nothing");
  rig.block(nullptr, 0, 64);
  AUD_CHECK(rig.answers.empty());
  refused({intArg(0)}, AUD_ERROR_STATE);
  rig.send("/report");
  AUD_CHECK(rig.next("/error").integers[0] == AUD_ERROR_STATE);
  rig.files(path);
  refused({}, AUD_ERROR_INVALID_ARGUMENT);
  refused({floatArg(0)}, AUD_ERROR_INVALID_ARGUMENT);
  refused({intArg(0), intArg(-1)}, AUD_ERROR_INVALID_ARGUMENT);
  refused({intArg(INT64_MAX)}, AUD_ERROR_INVALID_ARGUMENT);
  refused({intArg(INT64_MIN)}, AUD_ERROR_INVALID_ARGUMENT);
  refused({intArg(0), intArg(0), intArg(0), intArg(0)},
          AUD_ERROR_INVALID_ARGUMENT);
  // The files still wait; while they are written no other take starts.
  rig.send("/record", {intArg(0)});
  rig.block(nullptr, 0, 64);
  refused({intArg(0)}, AUD_ERROR_STATE);
  AUD_CHECK(rig.files(path) == AUD_ERROR_STATE);
  // A stop it cannot read is no stop.
  rig.send("/stop", {floatArg(1)});
  rig.send("/report");
  rig.block(nullptr, 0, 64);
  AUD_CHECK(rig.answers.empty());
  rig.send("/stop");
  AUD_CHECK(rig.next("/finished").integers[2] == AUD_FILE_TAKE_COMPLETE);
  // Files are for one take.
  refused({intArg(0)}, AUD_ERROR_STATE);
}

AUD_TEST(recorder_repeats_its_last_report) {
  Rig rig;
  rig.files(pathOf("repeat.flac"));
  rig.send("/record", {intArg(10), intArg(500), intArg(7)});
  rig.play({ramp(1000)}, 100);
  rig.finished(10, 500, AUD_FILE_TAKE_COMPLETE);
  rig.answers.clear();
  rig.send("/report");
  rig.block(nullptr, 0, 64);
  AUD_CHECK(rig.answers.size() == 2 && rig.answers[0].path == "/bus0");
  rig.finished(10, 500, AUD_FILE_TAKE_COMPLETE);
}

AUD_TEST(recorder_cancels) {
  const std::string path = pathOf("cancel.flac");
  Rig rig;
  for (const int64_t start : {0, 1000000}) {
    rig.files(path);
    AUD_CHECK(exists(path));
    rig.send("/record", {intArg(start)});
    const int64_t from = std::max(start, rig.position);
    rig.play({ramp(5000)}, 500);
    rig.send("/cancel");
    rig.finished(from, 0, AUD_FILE_TAKE_CANCELLED);
    AUD_CHECK(!exists(path));
  }
}

// ############################################################################
// Takes that are cut

AUD_TEST(recorder_cuts_a_take_when_the_clock_jumps) {
  const std::string path = pathOf("jump.flac");
  const std::vector<float> input = ramp(5000);
  for (const int64_t gap : {1, 48000, -200}) {
    Rig rig;
    rig.files(path);
    rig.send("/record", {intArg(100)});
    rig.play({input}, 500);
    rig.position += gap;
    rig.finished(100, 4900, AUD_FILE_TAKE_CUT);
    AUD_CHECK(fileOf(path) == part(input, 100, 4900));
  }
  // A take that waits for its start is cut too: its shift may be void.
  Rig rig;
  rig.files(path);
  rig.send("/record", {intArg(100000)});
  rig.play({input}, 500);
  rig.position += 1;
  rig.finished(100000, 0, AUD_FILE_TAKE_CUT);
}

AUD_TEST(recorder_cuts_a_take_when_the_engine_prepares) {
  const std::string path = pathOf("prepare.flac");
  const std::vector<float> input = ramp(5000);
  Rig rig;
  rig.files(path);
  rig.send("/record", {intArg(0)});
  rig.play({input}, 500);
  AUD_CHECK(aud_graph_suspend(rig.graph) == AUD_OK);
  AUD_CHECK(aud_graph_prepare(rig.graph, 44100, 256) == AUD_OK);
  // The file is closed already, before anything renders.
  AUD_CHECK(fileOf(path) == input);
  AUD_CHECK(aud_graph_resume(rig.graph) == AUD_OK);
  rig.finished(0, 5000, AUD_FILE_TAKE_CUT);
  // The next take has the new rate.
  AUD_CHECK(rig.files(path) == AUD_OK);
  AudFileReader* reader = aud_file_reader_open(path.c_str(), nullptr);
  aud_file_reader_close(reader);
  rig.send("/record", {intArg(rig.position), intArg(100)});
  rig.next("/finished");
  reader = aud_file_reader_open(path.c_str(), nullptr);
  AudFileInfo info{};
  info.struct_size = sizeof(AudFileInfo);
  AUD_CHECK(aud_file_reader_info(reader, &info) == AUD_OK);
  AUD_CHECK(info.sample_rate == 44100);
  aud_file_reader_close(reader);
}

AUD_TEST(recorder_closes_its_files_when_it_goes) {
  const std::string path = pathOf("gone.flac");
  const std::vector<float> input = ramp(5000);
  {
    Rig rig;
    rig.files(path);
    rig.send("/record", {intArg(0)});
    rig.play({input}, 500);
  }
  AUD_CHECK(fileOf(path) == input);
}

AUD_TEST(recorder_is_not_cut_by_the_transport) {
  const std::string path = pathOf("transport.flac");
  const std::vector<float> input = ramp(5000);
  Rig rig;
  rig.files(path);
  rig.send("/record", {intArg(0), intArg(5000)});
  const Channels channels = {input};
  for (size_t at = 0; at < 5000; at += 500) {
    AudTransportRequest request{};
    request.struct_size = sizeof(AudTransportRequest);
    request.type = at % 1000 == 0 ? AUD_TRANSPORT_REQUEST_START
                                  : AUD_TRANSPORT_REQUEST_STOP;
    request.at.struct_size = sizeof(AudTimestamp);
    AUD_CHECK(aud_graph_transport(rig.graph, &request) == AUD_OK);
    request.type = AUD_TRANSPORT_REQUEST_SEEK;
    AUD_CHECK(aud_graph_transport(rig.graph, &request) == AUD_OK);
    rig.block(&channels, at, 500);
  }
  rig.finished(0, 5000, AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(fileOf(path) == input);
}

#if !defined(_WIN32)
AUD_TEST(recorder_ends_a_take_whose_file_fails) {
  signal(SIGXFSZ, SIG_IGN);
  rlimit before{};
  getrlimit(RLIMIT_FSIZE, &before);
  rlimit small = before;
  small.rlim_cur = 65536;
  setrlimit(RLIMIT_FSIZE, &small);
  Rig rig;
  rig.files(pathOf("full_disk.flac"));
  rig.send("/record", {intArg(0)});
  const Channels input = noise(1, 480000, 24);
  Answer end;
  for (size_t at = 0; at < input[0].size() && end.path.empty(); at += 1000) {
    rig.block(&input, at, 1000);
    std::this_thread::sleep_for(std::chrono::microseconds(200));
    for (const Answer& answer : rig.answers) {
      if (answer.path == "/finished") end = answer;
    }
  }
  setrlimit(RLIMIT_FSIZE, &before);
  // Long before the end of the input.
  AUD_CHECK(!end.path.empty());
  AUD_CHECK(!end.path.empty() && end.integers[2] == AUD_FILE_TAKE_FAILED);
}
#endif

// ############################################################################
// Takes that wait for a level

namespace {

std::vector<AudMessageArg> armArgs(int64_t bus, float threshold,
                                   int64_t preRoll, int64_t frames,
                                   int64_t shift = 0) {
  return {intArg(bus), floatArg(threshold), intArg(preRoll), intArg(frames),
          intArg(shift)};
}

float levelOf(double db) { return static_cast<float>(std::pow(10, db / 20)); }

// A tone of 480 Hz in `samples` from `from` to `to`, whose first sample is
// its peak.
void tone(std::vector<float>& samples, size_t from, size_t to, float level) {
  for (size_t i = from; i < to; ++i) {
    samples[i] = level * static_cast<float>(
                             std::cos(2 * 3.14159265358979 * 0.01 *
                                      static_cast<double>(i - from)));
  }
}

}  // namespace

AUD_TEST(recorder_starts_with_the_sample_that_reaches_the_threshold) {
  const std::string path = pathOf("armed.flac");
  // A tone 300 ms behind arm, and one in the first and the last frame of a
  // block of 64, 256 and 1000 frames.
  for (const int64_t at : {14400, 32000, 31999}) {
    for (const uint32_t size : {64u, 256u, 1000u}) {
      for (const float threshold : {-60.0f, -30.0f, -12.0f}) {
        std::vector<float> input = ramp(60000);
        for (float& sample : input) sample *= 0.05f;
        tone(input, static_cast<size_t>(at), 60000, levelOf(threshold) * 1.001f);
        Rig rig;
        rig.files(path);
        rig.send("/arm", armArgs(0, threshold, 9600, 20000, 40));
        rig.play({input}, size);
        const Answer triggered = rig.next("/triggered");
        AUD_CHECK(triggered.integers.size() == 1);
        AUD_CHECK(triggered.integers[0] == at - 40);
        rig.finished(at - 9600 - 40, 20000, AUD_FILE_TAKE_COMPLETE);
        const std::vector<float> file = fileOf(path);
        AUD_CHECK(file.size() == 20000);
        AUD_CHECK_NEAR(file[9599], input[at - 1], 1e-6);
        AUD_CHECK_NEAR(file[9600], input[at], 1e-6);
        AUD_CHECK_NEAR(file[0], input[at - 9600], 1e-6);
        AUD_CHECK_NEAR(file[19999], input[at + 10399], 1e-6);
      }
    }
  }
}

AUD_TEST(recorder_starts_every_bus_at_the_frame_of_the_trigger) {
  const std::string a = pathOf("armed_bus0.flac");
  const std::string c = pathOf("armed_bus2.flac");
  Rig rig(3, 512, 2);
  // The bus that triggers has no file, the loud one is not asked.
  rig.files(a + "\n\n" + c);
  Channels input = {ramp(30000), std::vector<float>(30000), ramp(30000, 500)};
  tone(input[2], 3000, 6000, 0.9f);
  input[1][20001] = 0.5f;
  rig.send("/arm", armArgs(1, -20, 100, 5000));
  rig.play(input, 512);
  AUD_CHECK(rig.next("/triggered").integers[0] == 20001);
  rig.finished(19901, 5000, AUD_FILE_TAKE_COMPLETE);
  AUD_CHECK(fileOf(a) == part(input[0], 19901, 5000));
  AUD_CHECK(fileOf(c) == part(input[2], 19901, 5000));
}

AUD_TEST(recorder_compares_the_level_behind_the_trim) {
  const std::string path = pathOf("armed_trim.flac");
  std::vector<float> input(20000);
  tone(input, 10000, 20000, levelOf(-31));
  for (const float trim : {0.0f, 20.0f}) {
    Rig rig;
    rig.files(path);
    rig.param(AUD_FILE_RECORDER_PARAM_TRIM, trim);
    rig.send("/arm", armArgs(0, trim == 0 ? -30 : -12, 0, 1000));
    rig.play({input}, 480);
    if (trim == 0) {
      AUD_CHECK(rig.answers.empty());
      rig.send("/cancel");
      rig.finished(0, 0, AUD_FILE_TAKE_CANCELLED);
    } else {
      AUD_CHECK(rig.next("/triggered").integers[0] == 10000);
      rig.finished(10000, 1000, AUD_FILE_TAKE_COMPLETE);
      AUD_CHECK_NEAR(fileOf(path)[0], levelOf(-11), 1e-5);
    }
  }
  // A trim that rises takes the level over the threshold.
  Rig rig;
  rig.files(path);
  rig.param(AUD_FILE_RECORDER_PARAM_TRIM, 20, 20000);
  rig.send("/arm", armArgs(0, -30, 0, 1000));
  // 0.001 dB a frame: 10 dB behind 10000 frames.
  rig.play({std::vector<float>(20000, levelOf(-40))}, 480);
  const int64_t at = rig.next("/triggered").integers[0];
  AUD_CHECK(std::abs(at - 10000) <= 2);
}

AUD_TEST(recorder_waits_until_a_tone_that_sounds_has_fallen) {
  const std::string path = pathOf("armed_waits.flac");
  // 50 ms are 2400 frames. A tone that sounds, a pause of 40 ms, the tone
  // once more, 7 dB less, which is low enough, and a new tone.
  std::vector<float> input(60000);
  tone(input, 0, 20000, 0.5f);
  tone(input, 21920, 30000, 0.5f);
  tone(input, 30000, 40000, levelOf(-27));
  tone(input, 40000, 60000, 0.5f);
  {
    Rig rig;
    rig.files(path);
    rig.send("/arm", armArgs(0, -20, 100, 1000));
    rig.play({input}, 480);
    AUD_CHECK(rig.next("/triggered").integers[0] == 40000);
    rig.finished(39900, 1000, AUD_FILE_TAKE_COMPLETE);
  }
  // Exactly 50 ms are enough, a frame less is not.
  for (const int pause : {2400, 2399}) {
    std::vector<float> tones(10000);
    tone(tones, 0, 1001, 0.5f);
    std::fill_n(tones.begin() + 1001 + pause, 100, 0.5f);
    Rig rig;
    rig.files(path);
    rig.send("/arm", armArgs(0, -20, 0, 1000));
    rig.play({tones}, 480);
    AUD_CHECK(rig.answers.empty() == (pause == 2399));
  }
}

AUD_TEST(recorder_disarms_without_a_file) {
  const std::string path = pathOf("armed_gone.flac");
  const Channels quiet = {ramp(5000)};
  for (const char* message : {"/cancel", "/stop"}) {
    Rig rig;
    rig.files(path);
    rig.send("/arm", armArgs(0, -20, 0, 1000, 7));
    rig.play(quiet, 500);
    AUD_CHECK(exists(path));
    // Nothing to repeat while it is armed.
    rig.send("/report");
    rig.block(nullptr, 0, 64);
    AUD_CHECK(rig.answers.empty());
    rig.send(message);
    rig.finished(-7, 0, AUD_FILE_TAKE_CANCELLED);
    AUD_CHECK(!exists(path));
  }
  {
    Rig rig;
    rig.files(path);
    rig.send("/arm", armArgs(0, -20, 0, 1000));
    rig.play(quiet, 500);
    rig.position += 1;
    rig.finished(0, 0, AUD_FILE_TAKE_CUT);
    AUD_CHECK(!exists(path));
  }
  Rig rig;
  rig.files(path);
  rig.send("/arm", armArgs(0, -20, 0, 1000));
  rig.play(quiet, 500);
  AUD_CHECK(aud_graph_suspend(rig.graph) == AUD_OK);
  AUD_CHECK(aud_graph_prepare(rig.graph, kRate, 256) == AUD_OK);
  AUD_CHECK(aud_graph_resume(rig.graph) == AUD_OK);
  rig.finished(0, 0, AUD_FILE_TAKE_CUT);
  AUD_CHECK(!exists(path));
}

AUD_TEST(recorder_stops_and_repeats_a_triggered_take) {
  const std::string path = pathOf("armed_stop.flac");
  std::vector<float> input(10000);
  tone(input, 5000, 10000, 0.5f);
  Rig rig;
  rig.files(path);
  rig.send("/arm", armArgs(0, -20, 200, 100000));
  rig.play({input}, 500);
  AUD_CHECK(rig.next("/triggered").integers[0] == 5000);
  rig.send("/report");
  AUD_CHECK(rig.next("/triggered").integers[0] == 5000);
  const int64_t end = rig.position;
  rig.send("/stop");
  rig.finished(4800, end - 4800, AUD_FILE_TAKE_COMPLETE);
  // The next take was not triggered.
  rig.files(path);
  rig.send("/record", {intArg(0)});
  rig.send("/report");
  rig.block(nullptr, 0, 64);
  AUD_CHECK(rig.answers.empty());
}

AUD_TEST(recorder_refuses_to_arm_out_of_range) {
  Rig rig;
  const auto refused = [&](std::vector<AudMessageArg> args, int32_t code) {
    rig.send("/arm", std::move(args));
    const Answer error = rig.next("/error");
    AUD_CHECK(error.strings[0] == "/arm" && error.integers[0] == code);
  };
  refused(armArgs(0, -20, 0, 1000), AUD_ERROR_STATE);
  rig.files(pathOf("armed_refused.flac"));
  constexpr int32_t kBad = AUD_ERROR_INVALID_ARGUMENT;
  refused({}, kBad);
  refused({intArg(0), floatArg(-20), intArg(0)}, kBad);
  refused({intArg(0), intArg(-20), intArg(0), intArg(1000)}, kBad);
  refused({floatArg(0), floatArg(-20), intArg(0), intArg(1000)}, kBad);
  refused({intArg(0), floatArg(-20), intArg(0), floatArg(1000)}, kBad);
  refused(armArgs(-1, -20, 0, 1000), kBad);
  refused(armArgs(8, -20, 0, 1000), kBad);
  refused(armArgs(0, -60.1f, 0, 1000), kBad);
  refused(armArgs(0, -11.9f, 0, 1000), kBad);
  refused(armArgs(0, NAN, 0, 1000), kBad);
  refused(armArgs(0, -20, -1, 1000), kBad);
  refused(armArgs(0, -20, 24001, 100000), kBad);
  // The trigger would lie behind the end of the file.
  refused(armArgs(0, -20, 1000, 1000), kBad);
  // The files wait on; while it is armed no other take starts.
  rig.send("/arm", {intArg(0), floatArg(-20), intArg(24000), intArg(24001)});
  refused(armArgs(0, -20, 0, 1000), AUD_ERROR_STATE);
}

// ############################################################################
// Offline

AUD_TEST(recorder_loses_nothing_offline_in_ten_minutes) {
  const int64_t frames = 28800000;
  const std::string path = pathOf("ten_minutes.flac");
  Rig rig;
  rig.files(path);
  rig.send("/record", {intArg(0), intArg(frames)});
  const Channels second = {ramp(48000)};
  while (rig.position < frames) rig.play(second, 1000, AUD_PROCESS_OFFLINE);
  // The report came with the block that ended the take.
  AUD_CHECK(rig.answers.size() == 2);
  rig.finished(0, frames, AUD_FILE_TAKE_COMPLETE);
  AudFileReader* reader = aud_file_reader_open(path.c_str(), nullptr);
  AudFileInfo info{};
  info.struct_size = sizeof(AudFileInfo);
  AUD_CHECK(aud_file_reader_info(reader, &info) == AUD_OK);
  AUD_CHECK(info.frames == frames);
  int64_t read = 0;
  AUD_CHECK(readRange(reader, frames - 48000, 48000, &read) == second);
  aud_file_reader_close(reader);
}

// ############################################################################
// RealtimeSanitizer

namespace {

// Allocates on the audio thread when AUD_TEST_RTSAN_PROBE is set:
// scripts/test-native.js checks that the rtsan run catches it, so that its
// silence about the recorder means something.
const bool g_probe = std::getenv("AUD_TEST_RTSAN_PROBE") != nullptr;
char* volatile g_probeSink = nullptr;

class Probe : public AudNodeBase {
 public:
  Probe(const AudNodeDescriptor*, const AudHostApi*) : AudNodeBase(0) {}

 protected:
  void renderRange(const AudProcessContext&, uint32_t, uint32_t) override {
    if (!g_probe) return;
    g_probeSink = new char[16];
    delete[] g_probeSink;
  }
};

}  // namespace

AUD_TEST(rtsan_probe) {
  const AudNodeVTable vtable = AudNodeVTableFor<Probe>::vtable();
  AudNodeDescriptor descriptor = aud_file::recorderDescriptor();
  descriptor.type_id = "aud.test.probe";
  descriptor.num_params = 0;
  descriptor.vtable = &vtable;
  Rig rig;
  const AudHostApi* host = aud_graph_host_api(rig.graph);
  AUD_CHECK(host->register_node_type(host->host, &descriptor) == AUD_OK);
  AUD_CHECK(aud_graph_begin(rig.graph) == AUD_OK);
  const int32_t probe =
      aud_graph_create_node(rig.graph, "aud.test.probe", nullptr);
  AUD_CHECK(aud_graph_connect(rig.graph, AUD_GRAPH_NODE, 0, probe, 0, 0) ==
            AUD_OK);
  AUD_CHECK(aud_graph_commit(rig.graph) > 0);
  rig.block(nullptr, 0, 64);
}
