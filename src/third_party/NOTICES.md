# Third-party notices of aud_audio_file

`aud_audio_file` is published under the MIT license with Audanika as the
copyright holder (decision license-002); see `LICENSE` in the root of the
package. It vendors two third-party components, compiled by the package's
build hook (decision build-001), both on 2026-12-25 for the ticket
`flac_from_dart` of aud_audio_pm:

- `libflac` holds the encoder of libFLAC 1.5.0 (2025-02-11) from
  `flac-1.5.0.tar.xz` of https://github.com/xiph/flac/releases/tag/1.5.0,
  SHA-256 `f2c1c76592a82ffff8413ba3c4a1299b6c7ab06c734dee03fd88630485c2b920`:
  the files that a linker takes for encoding one block, on arm64 and on
  x86-64, and the headers they include, all unchanged and in the folders of
  the archive. `SOURCES.txt` names the sources, `INCLUDES.txt` the include
  directories; both lists are Audanika's. The decoder is among the sources
  because the encoder can verify itself with it; nothing of the package
  calls it. `win_utf8_io.c` is compiled on Windows only. The Ogg mapping, the
  metadata editor and the programs of the archive, which are partly under the
  GPL, are not vendored. `../config/config.h` is Audanika's and replaces the
  file that the build of libFLAC generates.
- `dr_libs` holds the decoders `dr_flac.h` (0.12.42) and `dr_wav.h`
  (0.13.15) of https://github.com/mackron/dr_libs, taken over from
  `aud_dsp_sampler` 1.0.0, with one change in `dr_flac.h` that its header
  names: the CPU caps are detected once per process, because files are opened
  on several threads at once. `dr_wav.h` is unchanged.

| Component | Path | License |
| --- | --- | --- |
| libFLAC | `libflac` | BSD-3-Clause, `libflac/COPYING.Xiph` |
| dr_libs | `dr_libs` | MIT-0 or public domain, `dr_libs/LICENSE` |

The reader and the writer around them are Audanika's own code. MIT, as the
package.
