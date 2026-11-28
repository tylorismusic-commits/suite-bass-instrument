// Suite Bass — fretboard click accuracy test
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>

#include "ui/panel.hpp"

int main() {
  suite::Shared shared;
  suite::Panel panel;
  int failures = 0;
  int checked = 0;

  for (int program = 0; program < 2; ++program) {
    suite::PanelState state;
    state.program = program;

    int lastNote = -1;
    bool lastOn = false;
    int events = 0;
    panel.onAudition = [&](int note, bool on) {
      lastNote = note;
      lastOn = on;
      ++events;
    };

    for (int note = 23; note <= 64; ++note) {
      double x = 0.0;
      double y = 0.0;
      if (!panel.photoDotCenter(state, note, &x, &y)) {
        continue;
      }
      ++checked;
      lastNote = -1;
      lastOn = false;
      events = 0;
      const bool consumed = panel.pointerDown(shared, state, x, y, false);
      if (!consumed || events != 1 || lastNote != note || !lastOn) {
        std::fprintf(stderr,
                     "program %d note %d: dot click gave note %d on=%d "
                     "events=%d consumed=%d at %.1f,%.1f\n",
                     program, note, lastNote, lastOn ? 1 : 0, events,
                     consumed ? 1 : 0, x, y);
        ++failures;
      }
      panel.pointerUp();
      if (events != 2 || lastNote != note || lastOn) {
        std::fprintf(stderr, "program %d note %d: release did not match\n",
                     program, note);
        ++failures;
      }
    }
  }

  // Open strings must dot on the nut (the shared view target is x=975).
  for (int program = 0; program < 2; ++program) {
    suite::PanelState openState;
    openState.program = program;
    for (int note : {23, 28, 33, 38, 43}) {
      double x = 0.0;
      double y = 0.0;
      if (!panel.photoDotCenter(openState, note, &x, &y)) {
        continue;
      }
      if (std::fabs(x - 975.0) > 2.0) {
        std::fprintf(stderr,
                     "program %d open note %d dotted at x=%.1f, not the nut\n",
                     program, note, x);
        ++failures;
      }
    }
  }

  // A held note should decay to its held brightness, then flash again when
  // retriggered.
  {
    suite::PanelState pulse;
    shared.noteOnUi(28, 100);
    panel.tick(shared, pulse);
    const float first = pulse.hit[28];
    for (int i = 0; i < 10; ++i) {
      panel.tick(shared, pulse);
    }
    const float held = pulse.hit[28];
    shared.noteOnUi(28, 100);
    panel.tick(shared, pulse);
    const float retrigger = pulse.hit[28];
    if (!(first > 0.99f && held < 0.60f && held > 0.40f &&
          retrigger > 0.99f)) {
      std::fprintf(stderr,
                   "pulse: first=%.2f held=%.2f retrigger=%.2f\n", first,
                   held, retrigger);
      ++failures;
    }
    shared.noteOffUi(28);
    // Released notes must clear quickly (four editor ticks).
    for (int i = 0; i < 4; ++i) {
      panel.tick(shared, pulse);
    }
    if (pulse.hit[28] > 0.01f) {
      std::fprintf(stderr, "release fade left hit=%.2f\n", pulse.hit[28]);
      ++failures;
    }
  }

  // A new note should clear dots from already-released notes.
  {
    suite::PanelState phrase;
    shared.noteOnUi(33, 100);
    panel.tick(shared, phrase);
    shared.noteOffUi(33);
    panel.tick(shared, phrase);
    shared.noteOnUi(29, 100);
    panel.tick(shared, phrase);
    if (phrase.hit[33] > 0.35f) {
      std::fprintf(stderr, "old dot lingered after new note: %.2f\n",
                   phrase.hit[33]);
      ++failures;
    }
    shared.noteOffUi(29);
  }

  // Mouse wheel over a knob should change its value.
  {
    suite::PanelState wheelState;
    wheelState.program = 0;
    const double before = shared.get(suite::P_RESONANCE);
    const bool up =
        panel.pointerScroll(shared, wheelState, 325.0, 474.0, 1.0, false);
    const double after = shared.get(suite::P_RESONANCE);
    const bool down =
        panel.pointerScroll(shared, wheelState, 325.0, 474.0, -1.0, false);
    const double back = shared.get(suite::P_RESONANCE);
    if (!up || !(after > before) || !down || !(back < after)) {
      std::fprintf(stderr, "wheel: up=%d down=%d before=%.2f after=%.2f back=%.2f\n",
                   up ? 1 : 0, down ? 1 : 0, before, after, back);
      ++failures;
    }
  }

  for (int program = 0; program < 2; ++program) {
    suite::PanelState help;
    help.program = program;
    const double hx = program == 0 ? 500.0 : 960.0;
    if (!panel.pointerDown(shared, help, hx, 405.0, false) ||
        !help.keyswitchHelp) {
      std::fprintf(stderr, "program %d: keyswitch help did not open\n",
                   program);
      ++failures;
    }
    panel.pointerDown(shared, help, 815.0, 466.0, false);
    if (help.keyswitchHelp) {
      std::fprintf(stderr, "program %d: keyswitch help did not close\n",
                   program);
      ++failures;
    }
    panel.pointerDown(shared, help, hx, 405.0, false);
    panel.pointerDown(shared, help, 20.0, 20.0, false);
    if (help.keyswitchHelp) {
      std::fprintf(stderr, "program %d: outside click did not close help\n",
                   program);
      ++failures;
    }
  }

  // Factory presets: 3 per bass, first two mono, third creative.
  {
    suite::Shared presetShared;
    for (int i = 0; i < 6; ++i) {
      suite::PanelState ps;
      panel.applyPreset(presetShared, ps, i);
      const int program = i < 3 ? 0 : 1;
      const int local = i % 3;
      if (ps.preset != i ||
          ((presetShared.get(suite::P_PROGRAM) > 0.5) != (program == 1)) ||
          ((presetShared.get(suite::P_MONO) > 0.5) != (local < 2)) ||
          ((presetShared.get(suite::P_WARM) > 0.5) != (local == 1))) {
        std::fprintf(stderr, "preset %d basic state mismatch\n", i);
        ++failures;
      }
      if (local == 2 &&
          (presetShared.get(suite::P_UNISON) < 0.2 ||
           presetShared.get(suite::P_WIDTH) < 0.7)) {
        std::fprintf(stderr, "preset %d is not creative enough\n", i);
        ++failures;
      }
      if (i == 5 && presetShared.get(suite::P_ARTIC) < 0.5) {
        std::fprintf(stderr, "black ghost preset does not select ghost\n");
        ++failures;
      }
    }

    suite::PanelState ui;
    ui.program = 0;
    panel.applyPreset(presetShared, ui, 0);
    if (!panel.pointerDown(presetShared, ui, 686.0, 34.0, false) ||
        !ui.presetOpen) {
      std::fprintf(stderr, "preset browser did not open\n");
      ++failures;
    }
    panel.pointerDown(presetShared, ui, 300.0, 330.0, false);
    if (ui.presetOpen || ui.preset != 2 ||
        presetShared.get(suite::P_PROGRAM) > 0.5 ||
        presetShared.get(suite::P_MONO) > 0.5 ||
        presetShared.get(suite::P_UNISON) < 0.2) {
      std::fprintf(stderr, "preset browser row did not apply blue space\n");
      ++failures;
    }
    panel.pointerDown(presetShared, ui, 618.0, 34.0, false);
    if (ui.preset != 3 || presetShared.get(suite::P_PROGRAM) < 0.5 ||
        presetShared.get(suite::P_MONO) < 0.5) {
      std::fprintf(stderr, "preset next did not select black mono\n");
      ++failures;
    }
    panel.pointerDown(presetShared, ui, 342.0, 34.0, false);
    if (ui.preset != 2) {
      std::fprintf(stderr, "preset previous did not return to blue space\n");
      ++failures;
    }
    panel.pointerDown(presetShared, ui, 480.0, 34.0, false);
    if (!ui.presetOpen) {
      std::fprintf(stderr, "preset name bar did not open the browser\n");
      ++failures;
    }
    panel.pointerDown(presetShared, ui, 20.0, 20.0, false);
    if (ui.presetOpen) {
      std::fprintf(stderr, "preset browser outside click did not close\n");
      ++failures;
    }
  }

  // Header legato mode button cycles Off -> Slide -> Hammer/Pull -> Auto.
  {
    suite::Shared legatoShared;
    suite::PanelState ls;
    ls.program = 0;
    for (int expected = 1; expected <= 3; ++expected) {
      panel.pointerDown(legatoShared, ls, 790.0, 34.0, false);
      if (static_cast<int>(legatoShared.get(suite::P_LEGATO) + 0.5) !=
              expected ||
          ls.legato != expected) {
        std::fprintf(stderr, "legato header button mode %d failed\n",
                     expected);
        ++failures;
      }
    }
    panel.pointerDown(legatoShared, ls, 790.0, 34.0, false);
    if (legatoShared.get(suite::P_LEGATO) > 0.5 || ls.legato != 0) {
      std::fprintf(stderr, "legato header button did not wrap to off\n");
      ++failures;
    }
  }

  // Header alt-pick button cycles Off -> 1/8 -> 1/16 -> 1/32 -> Off.
  {
    suite::Shared altShared;
    suite::PanelState as;
    as.program = 0;
    for (int expected = 1; expected <= 3; ++expected) {
      panel.pointerDown(altShared, as, 900.0, 34.0, false);
      if (static_cast<int>(altShared.get(suite::P_ALT_PICK) + 0.5) !=
              expected ||
          as.altPick != expected) {
        std::fprintf(stderr, "alt-pick header button mode %d failed\n",
                     expected);
        ++failures;
      }
    }
    panel.pointerDown(altShared, as, 900.0, 34.0, false);
    if (altShared.get(suite::P_ALT_PICK) > 0.5 || as.altPick != 0) {
      std::fprintf(stderr, "alt-pick header button did not wrap to off\n");
      ++failures;
    }
  }

  std::printf("fretboard: checked %d dot centres, %d failures\n", checked,
              failures);
  return failures == 0 ? 0 : 1;
}
