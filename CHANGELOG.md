# Changelog

## Unreleased

### Changed

- Build the FLAC decoder with MSVC on Windows

dr_flac.h takes the atomics of C++11 when it is compiled as C++

## 1.2.2 - 2026-12-26

### Changed

- Hide the decoders of dr_libs

## 1.2.1 - 2026-12-26

### Changed

- Record two channels of an input in the example
- Choose the input and the channel of each take on the loop-back page
- Show the level and the outline of both takes at one scale
- Describe the two takes of the example

## 1.2.0 - 2026-12-25

### Changed

- Record takes of a graph into FLAC files
- Start a take when the level of a bus rises
- Show the recorder in the example and the README
- Say what the tone of the example is for

## 1.1.0 - 2026-12-25

### Added

- Read and write FLAC and WAV files with AudAudioFile: info, read, blocks, write and create
- Add AudAudioFileFfi with the synchronous calls
- Add AudFileBench, which measures the speed of the decoder
- Vendor libFLAC 1.5.0, dr_flac 0.12.42 and dr_wav 0.13.15

### Changed

- Upgrade the SDK, the dependencies and the DNA
- Report headers that claim more than the file holds

### Removed

- Remove sum and sumAsync of the template

## 1.0.0 - 2026-11-14

### Changed

- Require Flutter 3.50 and Dart 3.14, build the DNA

## 0.1.1 - 2026-10-29

### Added

- Add a blog post about the placeholder app IDs

### Changed

- Use com.example IDs in the example

## 0.1.0 - 2026-10-28

### Changed

- Require Dart 3.13 and upgrade the dependencies

- Require Dart 3.13

- Upgrade dna_audanika to ^0.1.0

- Upgrade helix to ^1.14.0

- Set the identity the DNA layers ask for in dna/_vars.json

- Add the blog post of this change, in English and German

- Bring the README to the README template, in English and German

- Upgrade the dependencies published since the first pass

- Lift the lock file to the newest resolvable versions


## 0.0.3 - 2026-10-24

### Changed

- Define NOMINMAX before windows.h
- Resolve the example in a pub workspace

## 0.0.2 - 2026-10-08

### Added

- Initial boilerplate

### Changed

- Record the gg commit state
- Set up GitHub repo settings and branch rules
- Update dev dependencies
