<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Read and write FLAC and WAV

## Motivation

- The package was the template: two functions that add numbers, and a README
  that said nothing was implemented.
- An app that imports, draws or exports recordings needs their samples in
  Dart, with 24 bit intact and without a stutter of its UI.

## Strategy

- Decode with dr_flac and dr_wav, encode with libFLAC; all three are
  permissive and compiled by the build hook.
- One C API over them, with planar float buffers and the result codes of
  `aud_abi.h`.
- A Dart API of futures and streams on helper isolates, and the synchronous
  calls beside it for apps that bring an isolate of their own.
- Compile for the web, where every call throws an `UnsupportedError`.

## The codecs

- libFLAC 1.5.0 is vendored as the files a linker takes for encoding, found
  on arm64 and x86-64; `SOURCES.txt` lists them, a test checks the list.
- A `config.h` of our own reads the compiler instead of a generated file.
- The notices name versions, licenses and changes, and a script checks them.

## The reader

- The first four bytes decide the format, not the name of the file.
- A range starts at any frame; a range behind the end gives what exists.
- dr_flac skips a block whose checksum is wrong, and all samples behind it
  move. The reader notices and reports the damage instead.
- A FLAC stream that does not state its length is counted once when it is
  opened. The count is handed to the decoder as well: without it, every seek
  went to the first frame.
- WAV files tell the loops of the chunk `smpl`.

## The writer

- 24-bit samples come back bit for bit; 16 bit is dithered unless the caller
  turns it off. The noise has a fixed seed, so the same input gives the same
  file.
- Arguments are checked before the file is opened: a wrong bit depth does not
  destroy a file that is there.
- Blocks are written in the order of the calls, awaited or not; `cancel`
  deletes the file.

## Proof

- Native tests under the address, the undefined behaviour and the thread
  sanitizer; Dart tests over the same library.
- `afconvert` of macOS reads a file written here, sample for sample, and a
  file it wrote is read here.
- An Apple M5 decodes ten seconds in 3 to 11 ms, 930 to 3,300 times faster
  than real time.
- The example builds for macOS, iOS and Android.

## Breaking

- `sum` and `sumAsync` of the template are gone.

## Open Points

- Windows and Linux are written and not built yet.
- The speed on phones and tablets; `example/integration_test` measures it.
- The disk-streaming player, the recorder and the offline bounce.
