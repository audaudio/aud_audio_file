<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# The FLAC decoder builds with MSVC

## Motivation

- The build hook of the package compiles `dr_flac.h` as C++
- With the compiler of Visual Studio it failed: the header used the atomics of
  C11, `atomic_int` and `<stdatomic.h>`, which MSVC's C++ does not offer
- `dart test` therefore did not start on Windows

## Strategy

- Keep the vendored header as close to its source as possible
- Choose the atomics by the language: those of C++ in C++, those of C11 in C

## Implementation

- Under `__cplusplus` the header includes `<atomic>` and takes the functions
  and memory orders it uses by using-declarations
- The detected CPU capabilities are a `std::atomic<int>` there
- A C build is unchanged

## Result

- The 86 tests pass on Windows

## Open Points

- An update of `dr_libs` has to carry the change over
