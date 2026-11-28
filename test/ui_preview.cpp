// Suite Bass — UI preview renderer
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cairo.h>

#include <cstdio>
#include <vector>

#include "ui/panel.hpp"

namespace {

void render(const char* path, double scale, int program, bool notes,
            bool keyswitchHelp = false,
            const std::vector<int>& phrase = {}, int presetIndex = -1,
            bool presetOpen = false, int legatoMode = -1) {
  const int w = static_cast<int>(suite::kPanelWidth * scale);
  const int h = static_cast<int>(suite::kPanelHeight * scale);
  cairo_surface_t* surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  cairo_t* cr = cairo_create(surface);
  cairo_scale(cr, scale, scale);

  suite::Shared shared;
  shared.set(suite::P_PROGRAM, program);
  shared.set(suite::P_CUTOFF, 0.82);
  shared.set(suite::P_RESONANCE, 0.24);
  shared.set(suite::P_SWELL, 0.18);
  shared.set(suite::P_VIB_DEPTH, 0.35);
  shared.set(suite::P_TREMOLO, 0.10);
  shared.set(suite::P_UNISON, 0.22);
  shared.set(suite::P_WIDTH, 0.65);
  shared.set(suite::P_OUTPUT, 0.72);
  shared.libraryState.store(2);
  shared.loadedProgram.store(program * 2);
  shared.outPeak.store(0.55f);
  if (!phrase.empty()) {
    for (int note : phrase) {
      shared.noteOnUi(note, 100);
    }
  } else if (notes) {
    shared.noteOnUi(23, 112);
    shared.noteOnUi(program == 0 ? 35 : 40, 96);
  }

  suite::PanelState state;
  suite::Panel panel;
  panel.loadFont("assets/fonts");
  panel.loadImages("assets/bass");
  if (presetIndex >= 0) {
    panel.applyPreset(shared, state, presetIndex);
  }
  if (legatoMode >= 0) {
    shared.set(suite::P_LEGATO, legatoMode);
  }
  for (int i = 0; i < 6; ++i) {
    panel.tick(shared, state);
  }
  state.keyswitchHelp = keyswitchHelp;
  state.presetOpen = presetOpen;
  panel.draw(cr, shared, state);

  cairo_destroy(cr);
  cairo_surface_write_to_png(surface, path);
  cairo_surface_destroy(surface);
  std::printf("wrote %s\n", path);
}

} // namespace

int main() {
  render("suite-bass.png", 1.0, 0, true, false, {}, 0, false);
  render("suite-bass-black.png", 1.0, 1, true, false, {}, 3, false);
  render("suite-bass-0.9x.png", 0.9, 0, true, false, {}, 0, false);
  render("suite-bass@2x.png", 2.0, 0, false, false, {}, 0, false);
  render("suite-bass-keyswitches.png", 1.0, 1, false, true, {}, 3, false);
  render("suite-bass-presets.png", 1.0, 0, false, false, {}, 2, true);
  render("suite-bass-phrase.png", 1.0, 0, false, false, {28, 33, 29, 38},
         0, false);
  render("suite-bass-legato.png", 1.0, 1, true, false, {}, 3, false, 2);
  return 0;
}
