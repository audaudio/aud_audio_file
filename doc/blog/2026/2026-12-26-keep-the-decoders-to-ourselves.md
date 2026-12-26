<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Keep the decoders to ourselves

## Motivation

- A plugin links all its packages into one library. The decoders of `dr_libs` in
  this package were visible from outside, so a second package with `dr_libs` did
  not link beside it: 100 symbols were there twice

## Strategy

- Only the reader uses the decoders, so they belong into its unit

## Implementation

- `aud_file_reader.cpp` compiles `dr_flac.h` and `dr_wav.h` with their functions
  `static`. The unit `aud_dr_libs.c` is gone, also from the build hook
- Files are still opened by `aud_file_path.cpp`, so the decoders need no stdio

## Result

- The library exports the functions of this package and nothing of `dr_libs`
- All tests are green, those of the native code with the sanitizers, too

## Open Points

- libFLAC, the encoder, is still visible. Nobody else brings it yet
