<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Record takes of a graph into FLAC files

## Motivation

- The package wrote a FLAC file from samples that were there already. What runs
  through a graph could reach a file only through Dart, with gaps, and nobody
  could say which frame of the file was which moment.
- A tone played by hand is announced by nobody. A recorder that starts when it
  is told to loses its beginning.

## Strategy

- A node, `aud.file.recorder`, that takes the frames where they are exact, on
  the audio thread, and a thread of its own that encodes and writes them.
- One start and one end for up to eight buses, given as sample positions.
- `AudTakeRecorder` in Dart, whose future completes when the files are closed,
  however the take ended.

## The node

- The files are created when they are set, not when the take starts: a path that
  does not work fails at once, and the audio thread never waits for a disk.
- A ring of two seconds per bus lies between the two threads. What finds no room
  is silence in the file and a number in the report, so the frames behind it
  stay at their place.
- A trim of 0 to 60 dB per bus is in front of the file, the peak and the count
  of clipped samples.
- `shift` moves the take by the time a sound needs back to the input.
- A leap of the clock, a new rate or the end of the engine cuts the take: the
  file keeps what came before and says so.

## Armed

- `arm` compares every sample of one bus with a threshold and starts all buses
  at the same frame, up to half a second before it.
- The ring is the pre-roll. While the node is armed the audio thread overwrites
  it again and again, and the writer thread leaves it alone; one atomic store
  hands it over.
- The level has to be 6 dB lower for 50 ms first. A single sample says nothing,
  since every tone passes through zero.

## Proof

- 63 native tests under the address, the undefined behaviour, the realtime and
  the thread sanitizer; 87 tests in Dart that cover every line of `lib/`.
- With an engine on the null device a click played at a frame is in the file at
  that frame, for buffers of 128, 256 and 480 frames.
- Ten minutes in real time, eight buses, an isolate that is busy nine tenths of
  the time: no frame lost.
- The example has a loop-back page that shows the offset, 0 on the null device.

## Open Points

- The offset of real devices, measured with a cable: the table in the README is
  empty.
- Windows and Linux are written and not built yet.
