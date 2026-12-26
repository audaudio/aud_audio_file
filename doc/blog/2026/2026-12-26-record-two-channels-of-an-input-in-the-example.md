<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Record two channels of an input in the example

## Motivation

- The recorder writes several buses of a graph into a file each, from the same
  frame on. With an audio interface that means: two people on two microphones,
  two files.
- The example recorded one channel of the default input, so nobody could try
  that by hand.

## Strategy

- Extend the loop-back page instead of adding another one: the engine, the
  recorder and the click are there already.
- Let the null device play a different tone on each channel, so that a test can
  tell which channel a file holds.
- Show both takes at one scale, so that a sound that leaks from one channel into
  the other is seen.

## Choosing the input

- The page lists the inputs with the number of their channels, next to the
  default of the system. A device that comes or goes changes the list at once.
- Each take has a channel of its own; both may record the same one.
- A channel the input does not have stays chosen, and the page says that it is
  missing. Its take is silent rather than from somewhere else.
- The click of the loop-back comes back on the channel of the first take.

## The takes

- One recorder takes both channels in one take, so both files begin and end with
  the same frame.
- The page shows the level, the clipped samples and the outline of each, and
  where the file is.
- The outline is read from the file, not from the graph: what is seen is what
  was written.

## Dependency updates

- `aud_audio` 1.2.0 chooses an input while the engine plays and maps its
  channels to the input buses of the graph.
- `aud_audio_graph` 1.2.0 brings the pan that puts a tone on each channel of the
  null device.

## Proof

- `loop_back_test.dart` records both channels, straight and swapped. In every
  file the tone of its channel is louder than 0.05, the other one stays below
  0.0001.
- The same test chooses a channel on the page and records with the buttons.

## Open Points

- No audio interface was tried yet, only the null device with its two channels.
- The takes are shown, not played: there is no player for files in a graph yet.
