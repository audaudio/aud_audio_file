// @license
// Copyright (c) Audanika. All Rights Reserved.
//
// Use of this source code is governed by terms that can be
// found in the LICENSE file in the root of this package.

// Compiles the decoders of dr_libs; every other unit includes their headers
// for the declarations only. Files are opened by aud_file_path.cpp, so the
// decoders need no stdio of their own.

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "third_party/dr_libs/dr_flac.h"

#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "third_party/dr_libs/dr_wav.h"
