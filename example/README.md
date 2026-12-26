# aud_audio_file_example

Writes ten seconds of a chord as a FLAC file, tells what the file holds,
measures how fast the device decodes it and writes it again at the highest
compression.

The page "Loop-back" opens the input, plays a click, records it and shows how
many frames it is off its place; "Arm" waits for a sound. It starts with the
null device, whose output is its input. For a device, connect the output to the
input with a cable and switch the null device off.

"Record two takes" on the same page records two channels of the input at once,
until "Stop the takes": choose the input and the channel of each take above. Each
take is a file of its own, both begin with the same frame, and the page shows
their levels and outlines at one scale, so that a sound that leaks from one
channel into the other is seen. The null device plays a tone on each channel
meanwhile.

- Run the app: `flutter run -d <device>`
- Measure a device:
  `flutter test integration_test/file_speed_test.dart -d <device>`
- Test the loop-back and the two takes on the null device:
  `flutter test integration_test/loop_back_test.dart -d <device>`
- Record eight buses in real time while the isolate is busy:
  `flutter test integration_test/long_take_test.dart -d <device>
  --dart-define=MINUTES=10`
