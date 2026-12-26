<!--
@license
Copyright (c) Audanika. All Rights Reserved.

Use of this source code is governed by terms that can be
found in the LICENSE file in the root of this package.
-->

# Die Decoder für uns behalten

## Motivation

- Ein Plugin verlinkt alle seine Pakete in eine Bibliothek. Die Decoder aus `dr_libs`
  waren in diesem Paket von außen sichtbar, also ließ sich ein zweites Paket mit
  `dr_libs` nicht daneben verlinken: 100 Symbole gab es doppelt

## Strategie

- Nur der Leser benutzt die Decoder, also gehören sie in seine Einheit

## Umsetzung

- `aud_file_reader.cpp` kompiliert `dr_flac.h` und `dr_wav.h` mit `static` Funktionen.
  Die Einheit `aud_dr_libs.c` ist weg, auch aus dem Build-Hook
- Dateien öffnet weiter `aud_file_path.cpp`, die Decoder brauchen also kein stdio

## Ergebnis

- Die Bibliothek exportiert die Funktionen dieses Pakets und nichts aus `dr_libs`
- Alle Tests sind grün, die des nativen Codes auch mit den Sanitizern

## Offene Punkte

- libFLAC, der Encoder, ist weiter sichtbar. Noch bringt es sonst niemand mit
