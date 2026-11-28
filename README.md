# Suite Bass

**Version 0.2.1** · GPL-3.0-or-later · CLAP + LV2 · Linux

A modern instrument interface around the free **Karoryfer Black And Blue
Basses** sample library: a black hollowbody played with the fingers and a blue
solidbody played with a pick, both 5-string and both mapped across a live
fretboard with hit dots.

> Samples: **Black And Blue Basses** by Drogomir Smolken / Karoryfer Samples,
> released under CC0 1.0. The plugin source does not include the samples; the
> packaged GitHub release also carries the original library archive as a
> separate CC0 asset.
> https://github.com/sfzinstruments/karoryfer.black-and-blue-basses

The editor is 1040×580. Blue is the default bass on load.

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

The GitHub release and Gumroad product also carry the original archive as a
separate asset (`Black_And_Blue_Basses_1002.zip`). If you use that copy, unzip
it into `~/.local/share/suite-bass-instrument/Black_And_Blue_Basses/`. The
original Karoryfer source links are retained above and in the release notes.

## One-command install

The Gumroad product includes the plugin archive, `install.sh`, and the full
sample archive. The GitHub release carries the same three assets. Download
them into one folder and run:

```sh
bash install.sh
```

It installs the CLAP and LV2 bundles into `~/.clap` and `~/.lv2`, downloads the
original CC0 sample library (about 1 GB) if it is not already present, and
installs it under `~/.local/share/suite-bass-instrument/Black_And_Blue_Basses/`.
It needs Linux x86_64, `curl` or `wget`, `tar`, and `unzip` (or `python3`), and
roughly 2.5 GB of free temporary space.

Useful options:

```sh
bash install.sh --plugin-only   # plugin only
bash install.sh --samples-only  # samples only
bash install.sh --force         # reinstall existing files
```

Custom folders are supported with `CLAP_DIR`, `LV2_DIR` and
`SUITE_BASS_LIBRARY`.

## Features

- **Blue / Black** bass selection (blue picked bridge pickup, black
  fingerstyle neck pickup), normal and warm programs.
- **Preset browser** in the header with six factory states, three per bass.
  The first two per bass are mono; the third is a wider colour. Use the
  arrows for quick changes or the **PRESETS** card to browse them all.
- Near-black header and control deck, with the lit instrument stage left
  untouched.
- The engine keeps the last two basses cached and preloads the other bass in
  the background, so switching between blue and black is effectively instant
  after the initial load.
- **Live fretboard**, shown from the player's perspective with the low B on
  the top string and pitch ascending toward the bottom string. Note-on dots,
  note name, string/fret readout, and an `EXT` marker for the blue bass's
  extended low range.
- **Clickable fretboard**: click any string/fret cell to audition that note.
  The hit dots are calibrated to the actual fret-wire and string positions in
  the artwork, so the dot you see is the note you hear.
- Stylized **instrument illustrations** with a thin rim and soft shadow for the
  Suite stage. Both basses are pinned at the same nut position, overall scale
  and neck angle, so switching programs never moves or rescales the view. The
  headstock runs off the right edge, the fretboard fills the stage, and the
  body is framed like the reference instrument GUIs.
- Open strings show their dot **on the nut itself**; the blue bass's extended
  low range (E0–A♯0) is marked `EXT`. Repeated notes pulse so you can see
  retriggers; released dots clear quickly, and a new note accelerates dots
  left by already-released notes. Mouse wheel over a knob adjusts it; hold
  Shift for fine steps.
- **Articulation** keyswitches for the black bass: Pluck, Ghost, Staccato,
  Behind the bridge, Behind the bridge open. Host keyswitches are MIDI
  **12–16**; CLAP hosts display them as named keys in the piano roll, and the
  on-screen buttons follow incoming keyswitches. The **KEYSWITCHES** button
  opens a reference card.
- **Optional legato engine** on keyswitches **8–11**: Off, Slide, Hammer/Pull
  and Auto. `12` is Pluck on the black bass and Blue Normal on the blue bass, and returns Legato to Off.
  Host pitch bend is supported; hammer/pull softens the attack with a ~40 ms
  CC24 fade rather than the Ghost mute.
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

Black-bass host keyswitches:

```text
12 Pluck · 13 Ghost · 14 Staccato · 15 Behind the bridge · 16 Behind the bridge open
```

These are silent keyswitches: they change the articulation and never play as
notes. The library's own keyswitches live at 27–31 and are remapped
automatically. Keyswitches only apply while the black bass is selected; on the
blue bass MIDI 16 is the playable low E0 extension.

Legato/expression keyswitches work on both basses:

```text
8 Legato Off · 9 Slide · 10 Hammer/Pull · 11 Auto
```

`12` is also **Pluck** on the black bass and **Blue Normal** on the blue bass, and always returns Legato to **Off**.
The **LEGATO** button in the header cycles the same modes. Host pitch bend is
passed through to the engine (±2 semitones). Hammer/pull uses a ~40 ms CC24
attack fade instead of the extreme Ghost mute; slides are currently limited to
±2 semitones. Legato modes only affect overlapping/legato note changes, so
ordinary detached playing is unaffected when the mode is Off.

**ALT PICK** in the header simulates alternating picking on repeated notes:
`Off · 1/8 · 1/16 · 1/32`. Every other repeated same note gets ~18% less
velocity. The window follows the host tempo in CLAP; LV2 uses a 120 BPM
fallback.

![Legato mode](docs/suite-bass-legato.png)

![Keyswitch reference card](docs/suite-bass-keyswitches.png)

![Preset browser](docs/suite-bass-presets.png)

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

- Sample library and instrument design references: Drogomir Smolken /
  **Karoryfer Samples**, CC0.
- Instrument artwork: stylized illustrations prepared for this project from
  the user's reference images.
- SFZ engine: **sfizz**, BSD-2-Clause.
- Editor font: **Jost**, SIL OFL 1.1.
- Bass label font: **Rasa**, SIL OFL 1.1 (a nod to the Karoryfer house style).
- Plugin code: GPL-3.0-or-later.

The DjinnBass reference was used only as a layout inspiration; no Submission
Audio artwork or code is included.
