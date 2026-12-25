# aud_audio_file_example

Writes ten seconds of a chord as a FLAC file, tells what the file holds,
measures how fast the device decodes it and writes it again at the highest
compression.

- Run the app: `flutter run -d <device>`
- Measure a device:
  `flutter test integration_test/file_speed_test.dart -d <device>`
