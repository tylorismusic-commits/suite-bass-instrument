# Changelog

## 0.2.1 — 2026-11-28

- Fixed pitch bend in the CLAP build. The note port advertised only the CLAP
  note dialect, so hosts such as REAPER never sent the MIDI pitch-bend event
  drawn in the piano roll. The port now accepts CLAP **and** MIDI and prefers
  MIDI, which also carries CC and the note data hosts already send. The LV2
  build was already correct.
- Added host-test coverage for the advertised dialects and for raw MIDI
  note-on/off and `0xE0` pitch-bend events in both the CLAP and LV2 hosts.

## 0.2.0 — 2026-11-27

- New stylized instrument illustrations for both basses, replacing the photo
  cutouts. The artwork is pinned to the same nut, scale and neck angle on both
  programs, with the fretboard filling the stage and the headstock running off
  the right edge.
- Recalibrated the fretboard from the actual artwork: every fret wire and
  string row is measured, dots sit in the centre of each fret cell, and the low
  B is on the top string with pitch ascending toward the bottom string.
- The fretboard is now clickable. Clicking a string/fret auditions the note
  through the engine in CLAP, and through new `ui_note`/`ui_gate` control ports
  in LV2. Dragging across the fretboard retriggers the note under the pointer.
- Added a fretboard accuracy test covering every playable dot on both basses.
- Added host keyswitches on MIDI 12–16 for the black bass (Pluck, Ghost,
  Staccato, Behind the bridge, Behind the bridge open). They are silent, remap
  to the library's 27–31 keyswitches, and only apply while the black bass is
  selected. CLAP hosts show them as named notes in the piano roll; the on-screen
  buttons and the LV2 `ui_artic` status follow incoming keyswitches.
- Added a **KEYSWITCHES** button and reference card explaining the host
  keyswitch range and behaviour.
- Restyled the knobs after Suite Rack: cream centre caps, dark pointers, accent
  rings and fine tick marks. Tabs, pills and buttons now use the warm dark
  Suite Rack treatment with the active state in the selected bass's accent.
- Fixed open-string dots: fret-0 notes now dot on the nut itself instead of
  being skipped by the dot renderer. Repeated notes pulse on retrigger,
  released dots clear in roughly a tenth of a second, and a new note quickly
  clears dots left by already-released notes. The mouse wheel adjusts the knob
  under the pointer (Shift for fine steps).
- Added a six-state factory **preset browser** in the header: three states per
  bass, with the first two of each bass mono and the third a wider, more
  creative colour. Quick arrows and a full PRESETS card are included.
- Darkened the header and control deck to a near-black finish.
- Cached the last two loaded synths in the engine. After the current bass is
  ready, the other bass is preloaded in the background into the second cache
  slot, so the first blue <-> black switch is a cache hit as well. The initial
  program load still reads the samples normally; two basses stay in memory.
- Tightened the black bass rim so it follows the body curves without a
  detached halo.
- Added an opt-in legato engine with host keyswitches 8–11: Off, Slide,
  Hammer/Pull and Auto. Legato only affects overlapping note changes, so
  ordinary playing is unchanged while Off.
- Added host pitch-bend support (±2 semitones) and a ~40 ms CC24 attack fade
  for hammer/pull, avoiding the extreme Ghost mute. Slides use pitch bend and
  are currently limited to ±2 semitones.
- Added an **Alt Pick** setting (Off / 1/8 / 1/16 / 1/32) that lowers every
  other repeated same-note velocity. CLAP follows host tempo; LV2 uses a
  120 BPM fallback.
- Added the `Legato` parameter, header LEGATO button, CLAP note labels for
  8–16, and an LV2 `ui_legato` status port.
- Added the shared 12 keyswitch: Pluck on black, Blue Normal on blue, and it always resets Legato to Off.
- The Blue Bass / Black Bass stage labels now use **Rasa Bold**, the
  Karoryfer house typeface, as a nod to the original library.
- Added a soft dark wash behind the program badge so the label stays readable
  over the light blue finish, and moved the wordmark accent bar clear of the
  `S`.
- Tightened the editor to 1040×580, removing the dead space below the control
  row while keeping the credit and status line.
- Version is now shown from a single source (`version.hpp`).
- The GitHub release also carries the original Karoryfer sample archive as a
  separate CC0 asset, with the original source links retained.
- Added `install.sh` for one-command Linux installation of the plugin and the
  CC0 sample library. It is included in the GitHub release and Gumroad product.
- The Gumroad product now also carries the original 1 GB CC0 sample archive
  directly, alongside the plugin and installer.

## 0.1.0 — 2026-11-27

- First instrument build: a modern 1040×640 interface around the Karoryfer
  **Black And Blue Basses** CC0 SFZ library.
- Blue bass selected by default; switch between Blue and Black, with normal and
  warm programs.
- Live 5-string fretboard with hit dots, note names, string/fret readout and
  extended-low-range indication.
- Standard 5-string MIDI tuning (B0–G2), transposed internally into the
  library's one-octave-up SFZ map. Open strings dot at the nut; extended notes
  fan out below the nut.
- CC0 instrument photos cut out with a thin blurred rim and soft shadow.
- Both basses are pinned at the same nut position, overall scale and horizontal
  neck angle; switching programs does not move or rescale the view. The
  headstock stays attached and runs mostly off the right edge while the
  fretboard fills the stage; the body is framed like the reference instrument
  GUIs and the real body/neck proportions are preserved.
- Standard 5-string MIDI tuning is transposed internally into the library's
  one-octave-up SFZ map; open strings dot at the nut and the extended range
  fans out below it.
- Articulation keyswitches for the black bass (pluck, ghost, staccato, behind
  the bridge, behind-the-bridge open).
- Controls for swell, filter cutoff/resonance, vibrato depth, tremolo, unison,
  width, mono, low-string mode and output.
- CLAP and LV2 instruments with an embedded libsfizz engine and asynchronous
  program loading.
- Credits the original sample library and author in the editor.
