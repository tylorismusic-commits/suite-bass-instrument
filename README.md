# Suite Bass

**Version 0.1.0** · GPL-3.0-or-later · CLAP + LV2 · Linux

A modern instrument interface around the free **Karoryfer Black And Blue
Basses** sample library: a black hollowbody played with the fingers and a blue
solidbody played with a pick, both 5-string and both mapped across a live
fretboard with hit dots.

> Samples: **Black And Blue Basses** by Drogomir Smolken / Karoryfer Samples,
> released under CC0 1.0. This plugin does not redistribute the samples.
> https://github.com/sfzinstruments/karoryfer.black-and-blue-basses

The editor is 1040×640. Blue is the default bass on load.

![Suite Bass](docs/suite-bass.png)

![Suite Bass — black bass](docs/suite-bass-black.png)

## Sample library

Download `Black_And_Blue_Basses_1002.zip` from the Karoryfer release and unpack
it so this file exists:

```text
~/.local/share/suite-bass-instrument/Black_And_Blue_Basses/Programs/03-babyblue_all.sfz
```

Alternatively set `SUITE_BASS_LIBRARY` to the folder that contains `Programs/`.
The editor reports `LIBRARY MISSING` when it cannot find the library.

## Features

- **Blue / Black** bass selection (blue picked bridge pickup, black
  fingerstyle neck pickup), normal and warm programs.
- **Live fretboard**, shown from the player's perspective: low notes sit on
  the top string by the headstock, and higher notes move up the fretboard or
  down to the next string. Note-on dots, note name, string/fret readout, and an
  `EXT` marker for the blue bass's extended low range.
- Real **CC0 photographs** of both basses from the library's user guide, cut
  out with a thin rim and soft shadow for the Suite stage. Both basses are
  pinned at the same nut position, overall scale and horizontal neck angle, so
  switching programs never moves or rescales the view. The headstock remains
  attached and runs off the right edge, while the fretboard fills the stage and
  the body is framed like the reference instrument GUIs; their real body and
  neck proportions are preserved.
- Open strings show their dot **at the nut**; the blue bass's extended low
  range (E0–A♯0) fans out just below the nut with an `EXT` marker.
- **Articulation** keyswitches for the black bass: Pluck, Ghost, Staccato,
  Behind the bridge, Behind the bridge open.
- **Performance**: Swell, Preroll, Humanize, Release, Mono, Low String.
- **Tone**: filter Cutoff and Resonance, vibrato Depth/Speed/Delay/Fade,
  Tremolo, Wobble.
- **Space**: Unison and Width.
- **Output**: -24…+12 dB trim.

The deeper SFZ controls are present in the parameter list for automation even
where the first interface page keeps the surface focused.

## Tuning and MIDI

The instrument follows standard 5-string bass MIDI:

```text
B0 (23) · E1 (28) · A1 (33) · D2 (38) · G2 (43)
```

The blue bass adds E0–A♯0 below the low B and has 20 frets; the black bass has
21 frets. The engine transposes incoming MIDI up one octave into the sample
library's SFZ key map, so standard bass parts play at the correct pitch. The
readout always shows sounding pitch, e.g. `B0` for the open low B and
`STRING 5 · FRET 0`.

## Build

Requirements: Linux, C++17, CMake ≥ 3.16, `lv2`, `cairo`, `freetype2`, `x11`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCLAP_DIR="$HOME/.clap" -DLV2_DIR="$HOME/.lv2"
cmake --build build -j"$(nproc)"
cmake --install build
```

The CLAP bundle is `~/.clap/SuiteBass.clap`; the LV2 bundle is
`~/.lv2/suite-bass.lv2`.

## Credits

- Sample library and instrument photographs: Drogomir Smolken /
  **Karoryfer Samples**, CC0.
- SFZ engine: **sfizz**, BSD-2-Clause.
- Editor font: **Jost**, SIL OFL 1.1.
- Plugin code: GPL-3.0-or-later.

The DjinnBass reference was used only as a layout inspiration; no Submission
Audio artwork or code is included.
