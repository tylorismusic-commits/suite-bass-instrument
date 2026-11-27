// Suite Bass — panel.cpp
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/panel.hpp"

#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace suite {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Rgb {
  double r, g, b;
};

const Rgb kText{0.86, 0.90, 0.94};
const Rgb kDim{0.47, 0.53, 0.60};
const Rgb kFaint{0.26, 0.30, 0.35};
const Rgb kBlue{0.42, 0.68, 0.92};
const Rgb kBlueHot{0.55, 0.82, 1.0};
const Rgb kAmber{0.95, 0.67, 0.30};
const Rgb kMint{0.35, 0.88, 0.66};
const Rgb kPanel{0.075, 0.090, 0.112};
const Rgb kPanelHi{0.11, 0.13, 0.16};

constexpr double kBodyX = 42.0;
constexpr double kBodyY = 74.0;
constexpr double kBodyW = 292.0;
constexpr double kBodyH = 278.0;
constexpr double kNutX = 342.0;
constexpr double kFretEndX = 926.0;
constexpr double kFretTopNut = 168.0;
constexpr double kFretBotNut = 312.0;
constexpr double kFretTopEnd = 186.0;
constexpr double kFretBotEnd = 294.0;
constexpr double kStringY[5] = {288.0, 264.0, 240.0, 216.0, 192.0};
constexpr int kOpenKey[5] = {35, 40, 45, 50, 55};
constexpr int kFrets = 21;

void setRgb(cairo_t* cr, Rgb c, double a = 1.0) {
  cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

Rgb mix(Rgb a, Rgb b, double t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
          a.b + (b.b - a.b) * t};
}

void roundRect(cairo_t* cr, double x, double y, double w, double h,
               double r) {
  const double rr = std::min(r, std::min(w, h) * 0.5);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - rr, y + rr, rr, -kPi / 2, 0);
  cairo_arc(cr, x + w - rr, y + h - rr, rr, 0, kPi / 2);
  cairo_arc(cr, x + rr, y + h - rr, rr, kPi / 2, kPi);
  cairo_arc(cr, x + rr, y + rr, rr, kPi, 1.5 * kPi);
  cairo_close_path(cr);
}

double knobAngle(double v) { return (135.0 + 270.0 * v) * kPi / 180.0; }

double fretPos(int fret) {
  const double end = std::pow(2.0, -kFrets / 12.0);
  const double f = std::pow(2.0, -std::min(std::max(fret, 0), kFrets) / 12.0);
  return kNutX + (kFretEndX - kNutX) * (1.0 - f) / (1.0 - end);
}

double fretTop(double x) {
  const double t = (x - kNutX) / (kFretEndX - kNutX);
  return kFretTopNut + (kFretTopEnd - kFretTopNut) * t;
}

double fretBottom(double x) {
  const double t = (x - kNutX) / (kFretEndX - kNutX);
  return kFretBotNut + (kFretBotEnd - kFretBotNut) * t;
}

const char* const kNoteNames[12] = {"C",  "C#", "D",  "D#", "E",  "F",
                                    "F#", "G",  "G#", "A",  "A#", "B"};

} // namespace

std::string Panel::noteName(int key) {
  // The library's playable keys sit one octave above the sounding pitch.
  const int sounding = key - 12;
  const int pc = ((sounding % 12) + 12) % 12;
  const int oct = sounding / 12 - 1;
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%s%d", kNoteNames[pc], oct);
  return buf;
}

bool Panel::noteToFret(int key, int program, int* string, int* fret) {
  if (key < 35) {
    if (program == 0 && key >= 28) {
      *string = 0;
      *fret = -1;
      return true;
    }
    return false;
  }
  int best = 99;
  int bestString = -1;
  for (int s = 0; s < 5; ++s) {
    const int f = key - kOpenKey[s];
    if (f >= 0 && f <= kFrets && f < best) {
      best = f;
      bestString = s;
    }
  }
  if (bestString < 0) {
    return false;
  }
  *string = bestString;
  *fret = best;
  return true;
}

Panel::Panel() {
  grain_ = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 64, 64);
  unsigned char* data = cairo_image_surface_get_data(grain_);
  const int stride = cairo_image_surface_get_stride(grain_);
  unsigned int seed = 0x51u;
  for (int y = 0; y < 64; ++y) {
    for (int x = 0; x < 64; ++x) {
      seed = seed * 1664525u + 1013904223u;
      const unsigned char v = static_cast<unsigned char>(110 + ((seed >> 24) & 47));
      unsigned char* px = data + y * stride + x * 4;
      px[0] = v;
      px[1] = v;
      px[2] = v;
      px[3] = 255;
    }
  }
  cairo_surface_mark_dirty(grain_);
}

Panel::~Panel() {
  if (font_) {
    cairo_font_face_destroy(font_);
  }
  if (ftFace_) {
    FT_Done_Face(static_cast<FT_Face>(ftFace_));
  }
  if (ft_) {
    FT_Done_FreeType(static_cast<FT_Library>(ft_));
  }
  if (grain_) {
    cairo_surface_destroy(grain_);
  }
}

void Panel::loadFont(const std::string& dir) {
  const std::string path = dir + "/Jost-ExtraBold.ttf";
  FT_Library lib = nullptr;
  if (FT_Init_FreeType(&lib) != 0) {
    return;
  }
  FT_Face face = nullptr;
  if (FT_New_Face(lib, path.c_str(), 0, &face) != 0) {
    FT_Done_FreeType(lib);
    return;
  }
  cairo_font_face_t* cf = cairo_ft_font_face_create_for_ft_face(face, 0);
  if (font_) {
    cairo_font_face_destroy(font_);
  }
  if (ftFace_) {
    FT_Done_Face(static_cast<FT_Face>(ftFace_));
  }
  if (ft_) {
    FT_Done_FreeType(static_cast<FT_Library>(ft_));
  }
  ft_ = lib;
  ftFace_ = face;
  font_ = cf;
}

void Panel::text(cairo_t* cr, const char* s, double x, double y, double size,
                 int align, double r, double g, double b) const {
  cairo_set_font_face(cr, font_);
  cairo_set_font_size(cr, size);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, s, &ext);
  double tx = x;
  if (align == 1) {
    tx -= ext.width * 0.5 + ext.x_bearing;
  } else if (align == 2) {
    tx -= ext.width + ext.x_bearing;
  }
  cairo_matrix_t m;
  cairo_get_matrix(cr, &m);
  if (m.xx != 0.0 && m.yy != 0.0) {
    const double devX = std::round(m.xx * tx + m.x0);
    const double devY = std::round(m.yy * y + m.y0);
    tx = (devX - m.x0) / m.xx;
    y = (devY - m.y0) / m.yy;
  }
  cairo_set_source_rgb(cr, r, g, b);
  cairo_move_to(cr, tx, y);
  cairo_show_text(cr, s);
}

void Panel::text(cairo_t* cr, const std::string& s, double x, double y,
                 double size, int align, double r, double g, double b) const {
  text(cr, s.c_str(), x, y, size, align, r, g, b);
}

std::string Panel::valueText(uint32_t param, const Shared& shared) const {
  const double v = shared.get(param);
  char buf[48];
  switch (param) {
    case P_PROGRAM:
      return kProgramLabels[std::clamp(static_cast<int>(v + 0.5), 0, 1)];
    case P_WARM:
      return v > 0.5 ? "Warm" : "Normal";
    case P_ARTIC:
      return kArticLabels[std::clamp(static_cast<int>(v + 0.5), 0, 4)];
    case P_MONO:
    case P_LOW_STR:
      return v > 0.5 ? "On" : "Off";
    case P_OUTPUT: {
      const double db = 20.0 * std::log10(outputGain(static_cast<float>(v)));
      std::snprintf(buf, sizeof(buf), "%+.1f dB", db);
      return buf;
    }
    default:
      std::snprintf(buf, sizeof(buf), "%d%%",
                    static_cast<int>(v * 100.0 + 0.5));
      return buf;
  }
}

void Panel::tick(const Shared& shared, PanelState& state) {
  state.program = std::clamp(static_cast<int>(shared.get(P_PROGRAM) + 0.5), 0, 1);
  state.warm = shared.get(P_WARM) > 0.5;
  state.artic = std::clamp(static_cast<int>(shared.get(P_ARTIC) + 0.5), 0, 4);
  state.mono = shared.get(P_MONO) > 0.5;
  state.lowStr = shared.get(P_LOW_STR) > 0.5;
  state.libraryState = shared.libraryState.load(std::memory_order_relaxed);
  state.loadedProgram = shared.loadedProgram.load(std::memory_order_relaxed);
  state.outPeak = shared.outPeak.load(std::memory_order_relaxed);

  const uint64_t low = shared.activeLow();
  const uint64_t high = shared.activeHigh();
  state.lastNoteLife = std::max(0.0f, state.lastNoteLife - 0.012f);
  for (int n = 0; n < 128; ++n) {
    const bool on = (n < 64) ? ((low >> n) & 1ull) : ((high >> (n - 64)) & 1ull);
    state.active[n] = on;
    const uint32_t trig = shared.triggerCount(n);
    if (trig != state.seen[n]) {
      state.seen[n] = trig;
      state.hit[n] = 1.0f;
      state.hitVel[n] = shared.noteVelocity(n) / 127.0f;
      state.lastNote = n;
      state.lastNoteLife = 1.0f;
    } else if (on) {
      state.hit[n] = std::max(state.hit[n], 0.42f);
    } else {
      state.hit[n] = std::max(0.0f, state.hit[n] - 0.045f);
    }
  }
}

void Panel::draw(cairo_t* cr, const Shared& shared, const PanelState& state) {
  layout(state);
  cairo_font_options_t* fo = cairo_font_options_create();
  cairo_surface_get_font_options(cairo_get_target(cr), fo);
  cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_FULL);
  cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_ON);
  cairo_set_font_options(cr, fo);
  cairo_font_options_destroy(fo);

  cairo_set_source_rgb(cr, 0.035, 0.045, 0.060);
  cairo_paint(cr);

  drawHeader(cr, shared, state);
  drawStage(cr, state);
  drawControls(cr, shared, state);

  for (const Widget& w : widgets_) {
    drawWidget(cr, w, shared, state);
  }

  if (dragParam_ >= 0) {
    drawValueBubble(cr, static_cast<uint32_t>(dragParam_),
                    shared.get(static_cast<uint32_t>(dragParam_)));
  }
}

void Panel::drawHeader(cairo_t* cr, const Shared&, const PanelState& state) const {
  cairo_pattern_t* bar = cairo_pattern_create_linear(0, 0, 0, 56);
  cairo_pattern_add_color_stop_rgb(bar, 0.0, 0.085, 0.10, 0.125);
  cairo_pattern_add_color_stop_rgb(bar, 1.0, 0.045, 0.055, 0.070);
  cairo_rectangle(cr, 0, 0, kPanelWidth, 56);
  cairo_set_source(cr, bar);
  cairo_fill(cr);
  cairo_pattern_destroy(bar);

  setRgb(cr, {1, 1, 1}, 0.10);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, 0, 55.5);
  cairo_line_to(cr, kPanelWidth, 55.5);
  cairo_stroke(cr);

  text(cr, "SUITE BASS", 26, 32, 19.0, 0, 0.90, 0.93, 0.96);
  text(cr, "BLACK & BLUE BASSES", 27, 46, 7.8, 0, kDim.r, kDim.g, kDim.b);

  const Rgb accent = state.program == 0 ? kBlueHot : kAmber;
  setRgb(cr, accent, 0.85);
  roundRect(cr, 26, 12, 3, 30, 1.5);
  cairo_fill(cr);

  // A tiny input/activity lamp.
  const float peak = std::min(1.0f, state.outPeak * 1.6f);
  setRgb(cr, peak > 0.92f ? Rgb{0.95, 0.35, 0.30} : kMint, 0.25 + 0.75 * peak);
  cairo_arc(cr, 998, 28, 4.0, 0, 2 * kPi);
  cairo_fill(cr);
  text(cr, "MIDI", 986, 44, 7.0, 2, kDim.r, kDim.g, kDim.b);
}

void Panel::drawStage(cairo_t* cr, const PanelState& state) const {
  cairo_pattern_t* bg = cairo_pattern_create_linear(0, 56, 0, 360);
  cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.028, 0.045, 0.070);
  cairo_pattern_add_color_stop_rgb(bg, 0.55, 0.038, 0.058, 0.085);
  cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.018, 0.024, 0.034);
  cairo_rectangle(cr, 0, 56, kPanelWidth, 304);
  cairo_set_source(cr, bg);
  cairo_fill(cr);
  cairo_pattern_destroy(bg);

  const Rgb glow = state.program == 0 ? Rgb{0.22, 0.48, 0.75}
                                      : Rgb{0.58, 0.40, 0.22};
  cairo_pattern_t* radial = cairo_pattern_create_radial(560, 190, 20, 560, 190, 430);
  cairo_pattern_add_color_stop_rgba(radial, 0.0, glow.r, glow.g, glow.b, 0.20);
  cairo_pattern_add_color_stop_rgba(radial, 0.55, glow.r, glow.g, glow.b, 0.07);
  cairo_pattern_add_color_stop_rgba(radial, 1.0, 0, 0, 0, 0.0);
  cairo_rectangle(cr, 0, 56, kPanelWidth, 304);
  cairo_set_source(cr, radial);
  cairo_fill(cr);
  cairo_pattern_destroy(radial);

  // Floor grid.
  setRgb(cr, {0.35, 0.60, 0.85}, 0.055);
  cairo_set_line_width(cr, 1.0);
  for (int i = 0; i <= 14; ++i) {
    const double y = 302 + i * i * 0.42;
    cairo_move_to(cr, 0, y);
    cairo_line_to(cr, kPanelWidth, y);
  }
  for (int i = -10; i <= 10; ++i) {
    cairo_move_to(cr, 520 + i * 42, 302);
    cairo_line_to(cr, 520 + i * 128, 360);
  }
  cairo_stroke(cr);

  drawBass(cr, state);
  drawFretboard(cr, state);

  // Program badge.
  const char* bass = state.program == 0 ? "BLUE BASS" : "BLACK BASS";
  const char* style = state.program == 0 ? "PICK · BRIDGE PICKUP"
                                         : "FINGER · NECK PICKUP";
  setRgb(cr, state.program == 0 ? kBlueHot : kAmber, 0.9);
  text(cr, bass, 26, 86, 11.0, 0, state.program == 0 ? kBlueHot.r : kAmber.r,
       state.program == 0 ? kBlueHot.g : kAmber.g,
       state.program == 0 ? kBlueHot.b : kAmber.b);
  text(cr, style, 26, 98, 7.2, 0, kDim.r, kDim.g, kDim.b);

  // Live note readout.
  if (state.lastNote >= 0) {
    const std::string name = noteName(state.lastNote);
    int string = -1;
    int fret = -1;
    noteToFret(state.lastNote, state.program, &string, &fret);
    char detail[48];
    if (string >= 0 && fret >= 0) {
      std::snprintf(detail, sizeof(detail), "STRING %d · FRET %d", 5 - string,
                    fret);
    } else if (string >= 0) {
      std::snprintf(detail, sizeof(detail), "STRING %d · OPEN", 5 - string);
    } else {
      detail[0] = '\0';
    }
    text(cr, name, 1000, 88, 26.0, 2, 0.90, 0.94, 0.98);
    if (detail[0]) {
      text(cr, detail, 1000, 102, 7.5, 2, kDim.r, kDim.g, kDim.b);
    }
  }

  if (state.libraryState == 3) {
    setRgb(cr, {0, 0, 0}, 0.55);
    roundRect(cr, 300, 130, 440, 88, 7);
    cairo_fill(cr);
    setRgb(cr, kAmber, 0.9);
    roundRect(cr, 300.5, 130.5, 439, 87, 7);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    text(cr, "BASS LIBRARY NOT FOUND", 520, 158, 12.0, 1, kText.r, kText.g,
         kText.b);
    text(cr, "Put Black_And_Blue_Basses in ~/.local/share/suite-bass-instrument",
         520, 176, 8.0, 1, kDim.r, kDim.g, kDim.b);
    text(cr, "or set SUITE_BASS_LIBRARY to the folder containing Programs/",
         520, 190, 8.0, 1, kDim.r, kDim.g, kDim.b);
  } else if (state.libraryState == 1) {
    text(cr, "LOADING BASS LIBRARY…", 520, 340, 8.5, 1, kDim.r, kDim.g,
         kDim.b);
  }
}

void Panel::drawBass(cairo_t* cr, const PanelState& state) const {
  const bool blue = state.program == 0;
  const Rgb bodyTop = blue ? Rgb{0.38, 0.62, 0.82} : Rgb{0.145, 0.170, 0.210};
  const Rgb bodyBot = blue ? Rgb{0.20, 0.36, 0.55} : Rgb{0.045, 0.055, 0.075};

  // Contact shadow.
  cairo_save(cr);
  cairo_translate(cr, 190, 352);
  cairo_scale(cr, 1.0, 0.13);
  cairo_pattern_t* shadow = cairo_pattern_create_radial(0, 0, 10, 0, 0, 190);
  cairo_pattern_add_color_stop_rgba(shadow, 0.0, 0, 0, 0, 0.62);
  cairo_pattern_add_color_stop_rgba(shadow, 0.7, 0, 0, 0, 0.22);
  cairo_pattern_add_color_stop_rgba(shadow, 1.0, 0, 0, 0, 0.0);
  cairo_set_source(cr, shadow);
  cairo_arc(cr, 0, 0, 190, 0, 2 * kPi);
  cairo_fill(cr);
  cairo_pattern_destroy(shadow);
  cairo_restore(cr);

  // Body shape.
  cairo_new_path(cr);
  cairo_move_to(cr, 248, 84);
  cairo_curve_to(cr, 286, 80, 318, 94, 326, 118);
  cairo_curve_to(cr, 334, 144, 324, 168, 304, 180);
  cairo_curve_to(cr, 290, 190, 282, 200, 278, 212);
  cairo_curve_to(cr, 290, 242, 296, 276, 288, 304);
  cairo_curve_to(cr, 310, 316, 320, 330, 306, 344);
  cairo_curve_to(cr, 292, 354, 262, 346, 244, 330);
  cairo_curve_to(cr, 202, 352, 124, 356, 78, 332);
  cairo_curve_to(cr, 40, 312, 26, 262, 30, 210);
  cairo_curve_to(cr, 34, 154, 64, 108, 112, 90);
  cairo_curve_to(cr, 162, 72, 216, 74, 248, 84);
  cairo_close_path(cr);

  cairo_pattern_t* fill = cairo_pattern_create_linear(60, 80, 280, 340);
  cairo_pattern_add_color_stop_rgb(fill, 0.0, bodyTop.r, bodyTop.g, bodyTop.b);
  cairo_pattern_add_color_stop_rgb(fill, 1.0, bodyBot.r, bodyBot.g, bodyBot.b);
  cairo_set_source(cr, fill);
  cairo_fill_preserve(cr);
  cairo_pattern_destroy(fill);

  // Wood grain, clipped to the body.
  cairo_save(cr);
  cairo_clip_preserve(cr);
  for (int i = 0; i < 22; ++i) {
    const double y = 88 + i * 11.5;
    cairo_move_to(cr, 34, y);
    for (double x = 34; x <= 334; x += 8) {
      const double wob = std::sin(x * 0.028 + i * 1.7) * 2.6 +
                         std::sin(x * 0.011 + i) * 4.0;
      cairo_line_to(cr, x, y + wob);
    }
    setRgb(cr, blue ? Rgb{0.72, 0.86, 0.98} : Rgb{0.32, 0.38, 0.46},
           blue ? 0.10 : 0.15);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
  }
  cairo_restore(cr);

  // Gloss highlight on the upper bout.
  cairo_save(cr);
  cairo_new_path(cr);
  cairo_move_to(cr, 248, 84);
  cairo_curve_to(cr, 286, 80, 318, 94, 326, 118);
  cairo_curve_to(cr, 334, 144, 324, 168, 304, 180);
  cairo_curve_to(cr, 290, 190, 282, 200, 278, 212);
  cairo_curve_to(cr, 290, 242, 296, 276, 288, 304);
  cairo_curve_to(cr, 310, 316, 320, 330, 306, 344);
  cairo_curve_to(cr, 292, 354, 262, 346, 244, 330);
  cairo_curve_to(cr, 202, 352, 124, 356, 78, 332);
  cairo_curve_to(cr, 40, 312, 26, 262, 30, 210);
  cairo_curve_to(cr, 34, 154, 64, 108, 112, 90);
  cairo_curve_to(cr, 162, 72, 216, 74, 248, 84);
  cairo_close_path(cr);
  cairo_clip(cr);
  cairo_pattern_t* gloss = cairo_pattern_create_radial(118, 142, 8, 118, 142, 190);
  cairo_pattern_add_color_stop_rgba(gloss, 0.0, 1, 1, 1, blue ? 0.20 : 0.10);
  cairo_pattern_add_color_stop_rgba(gloss, 0.6, 1, 1, 1, 0.035);
  cairo_pattern_add_color_stop_rgba(gloss, 1.0, 1, 1, 1, 0.0);
  cairo_set_source(cr, gloss);
  cairo_paint(cr);
  cairo_pattern_destroy(gloss);
  cairo_restore(cr);

  // Body rim.
  setRgb(cr, {0, 0, 0}, 0.55);
  cairo_set_line_width(cr, 2.0);
  cairo_stroke(cr);
  setRgb(cr, blue ? Rgb{0.78, 0.90, 1.0} : Rgb{0.62, 0.69, 0.80}, 0.55);
  cairo_set_line_width(cr, 1.0);
  cairo_new_path(cr);
  cairo_move_to(cr, 248, 90);
  cairo_curve_to(cr, 284, 86, 312, 99, 320, 120);
  cairo_curve_to(cr, 327, 143, 318, 164, 300, 176);
  cairo_curve_to(cr, 286, 186, 277, 199, 273, 212);
  cairo_curve_to(cr, 285, 242, 291, 275, 283, 302);
  cairo_curve_to(cr, 302, 314, 313, 330, 301, 341);
  cairo_curve_to(cr, 289, 350, 263, 342, 246, 326);
  cairo_curve_to(cr, 202, 347, 126, 351, 81, 328);
  cairo_curve_to(cr, 45, 309, 32, 261, 36, 211);
  cairo_curve_to(cr, 40, 157, 68, 113, 114, 96);
  cairo_curve_to(cr, 163, 78, 216, 80, 248, 90);
  cairo_stroke(cr);

  // Pickguard.
  cairo_new_path(cr);
  cairo_move_to(cr, 128, 132);
  cairo_curve_to(cr, 180, 116, 228, 128, 244, 158);
  cairo_curve_to(cr, 256, 184, 250, 236, 228, 264);
  cairo_curve_to(cr, 206, 290, 164, 292, 144, 270);
  cairo_curve_to(cr, 124, 246, 120, 166, 128, 132);
  cairo_close_path(cr);
  const Rgb pg = blue ? Rgb{0.095, 0.115, 0.145} : Rgb{0.075, 0.085, 0.105};
  cairo_pattern_t* guard = cairo_pattern_create_linear(120, 130, 250, 280);
  cairo_pattern_add_color_stop_rgb(guard, 0.0, pg.r + 0.045, pg.g + 0.05,
                                   pg.b + 0.06);
  cairo_pattern_add_color_stop_rgb(guard, 1.0, pg.r, pg.g, pg.b);
  cairo_set_source(cr, guard);
  cairo_fill(cr);
  cairo_pattern_destroy(guard);
  setRgb(cr, blue ? Rgb{0.55, 0.68, 0.82} : Rgb{0.28, 0.32, 0.38}, 0.45);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  if (!blue) {
    // Hollowbody f-hole suggestion.
    cairo_new_path(cr);
    cairo_move_to(cr, 106, 128);
    cairo_curve_to(cr, 90, 148, 94, 196, 108, 216);
    cairo_curve_to(cr, 120, 234, 112, 258, 96, 270);
    setRgb(cr, {0.020, 0.024, 0.030}, 0.95);
    cairo_set_line_width(cr, 8.0);
    cairo_stroke(cr);
    setRgb(cr, {0.66, 0.72, 0.82}, 0.55);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);
  }

  // Bridge and pickups.
  setRgb(cr, {0.12, 0.13, 0.15});
  roundRect(cr, 90, 196, 24, 84, 4);
  cairo_fill(cr);
  setRgb(cr, {0.62, 0.66, 0.70}, 0.9);
  roundRect(cr, 94, 202, 16, 72, 3);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  for (int i = 0; i < 2; ++i) {
    const double py = 202.0 + i * 54.0;
    setRgb(cr, {0.045, 0.05, 0.06});
    roundRect(cr, 154, py, 78, 26, 4);
    cairo_fill(cr);
    setRgb(cr, {0.62, 0.68, 0.76}, 0.55);
    cairo_set_line_width(cr, 1.0);
    roundRect(cr, 154.5, py + 0.5, 77, 25, 4);
    cairo_stroke(cr);
    setRgb(cr, {0.55, 0.58, 0.62}, 0.55);
    for (int pole = 0; pole < 6; ++pole) {
      cairo_arc(cr, 164 + pole * 12, py + 13, 1.6, 0, 2 * kPi);
      cairo_fill(cr);
    }
  }

  // Control plate and knobs.
  setRgb(cr, blue ? Rgb{0.085, 0.10, 0.125} : Rgb{0.045, 0.052, 0.062}, 0.92);
  roundRect(cr, 238, 268, 52, 56, 7);
  cairo_fill(cr);
  setRgb(cr, {0.62, 0.68, 0.76}, 0.40);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, 238.5, 268.5, 51, 55, 7);
  cairo_stroke(cr);
  for (int i = 0; i < 2; ++i) {
    const double kx = 252.0 + i * 24.0;
    const double ky = 296.0;
    setRgb(cr, {0.06, 0.07, 0.08});
    cairo_arc(cr, kx, ky, 6.5, 0, 2 * kPi);
    cairo_fill(cr);
    setRgb(cr, {0.75, 0.78, 0.82}, 0.8);
    cairo_arc(cr, kx, ky, 5.0, 0, 2 * kPi);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
  }

  // Neck blank.
  cairo_new_path(cr);
  cairo_move_to(cr, 300, 174);
  cairo_line_to(cr, 934, 184);
  cairo_line_to(cr, 934, 298);
  cairo_line_to(cr, 300, 306);
  cairo_close_path(cr);
  cairo_pattern_t* neck = cairo_pattern_create_linear(300, 180, 934, 300);
  const Rgb n0 = blue ? Rgb{0.66, 0.50, 0.32} : Rgb{0.26, 0.17, 0.12};
  const Rgb n1 = blue ? Rgb{0.48, 0.34, 0.20} : Rgb{0.16, 0.10, 0.07};
  cairo_pattern_add_color_stop_rgb(neck, 0.0, n0.r, n0.g, n0.b);
  cairo_pattern_add_color_stop_rgb(neck, 1.0, n1.r, n1.g, n1.b);
  cairo_set_source(cr, neck);
  cairo_fill(cr);
  cairo_pattern_destroy(neck);

  // Fingerboard.
  cairo_new_path(cr);
  cairo_move_to(cr, 336, 170);
  cairo_line_to(cr, 930, 186);
  cairo_line_to(cr, 930, 294);
  cairo_line_to(cr, 336, 310);
  cairo_close_path(cr);
  cairo_pattern_t* board = cairo_pattern_create_linear(336, 180, 336, 310);
  cairo_pattern_add_color_stop_rgb(board, 0.0, 0.115, 0.080, 0.058);
  cairo_pattern_add_color_stop_rgb(board, 0.55, 0.075, 0.050, 0.036);
  cairo_pattern_add_color_stop_rgb(board, 1.0, 0.045, 0.030, 0.022);
  cairo_set_source(cr, board);
  cairo_fill(cr);
  cairo_pattern_destroy(board);
  setRgb(cr, {1, 1, 1}, 0.08);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  // Neck/headstock.
  cairo_new_path(cr);
  cairo_move_to(cr, 930, 184);
  cairo_curve_to(cr, 958, 180, 982, 186, 1006, 196);
  cairo_curve_to(cr, 1018, 204, 1018, 276, 1006, 286);
  cairo_curve_to(cr, 982, 294, 958, 300, 930, 296);
  cairo_close_path(cr);
  cairo_pattern_t* hs = cairo_pattern_create_linear(930, 200, 1018, 282);
  cairo_pattern_add_color_stop_rgb(hs, 0.0, n0.r, n0.g, n0.b);
  cairo_pattern_add_color_stop_rgb(hs, 1.0, n1.r, n1.g, n1.b);
  cairo_set_source(cr, hs);
  cairo_fill(cr);
  cairo_pattern_destroy(hs);
  setRgb(cr, {0, 0, 0}, 0.45);
  cairo_set_line_width(cr, 1.2);
  cairo_stroke(cr);

  // Tuners.
  for (int i = 0; i < 5; ++i) {
    const double tx = 944 + i * 14.5;
    const double ty = (i % 2 == 0) ? 196.0 : 284.0;
    setRgb(cr, {0.10, 0.11, 0.13});
    cairo_arc(cr, tx, ty, 4.6, 0, 2 * kPi);
    cairo_fill(cr);
    setRgb(cr, {0.72, 0.76, 0.80}, 0.9);
    cairo_arc(cr, tx, ty, 3.0, 0, 2 * kPi);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
  }
  setRgb(cr, {0.08, 0.09, 0.10}, 0.9);
  roundRect(cr, 952, 233, 30, 14, 3);
  cairo_fill(cr);

  // Strings over the body and neck.
  for (int i = 0; i < 5; ++i) {
    const double y = kStringY[i];
    const double w = 2.5 - i * 0.32;
    setRgb(cr, {0, 0, 0}, 0.55);
    cairo_set_line_width(cr, w + 1.4);
    cairo_move_to(cr, 112, y);
    cairo_line_to(cr, 990, y);
    cairo_stroke(cr);
    setRgb(cr, {0.78, 0.82, 0.86}, 0.9);
    cairo_set_line_width(cr, w);
    cairo_move_to(cr, 112, y);
    cairo_line_to(cr, 990, y);
    cairo_stroke(cr);
    setRgb(cr, {1, 1, 1}, 0.45);
    cairo_set_line_width(cr, std::max(0.6, w * 0.35));
    cairo_move_to(cr, 112, y - 0.6);
    cairo_line_to(cr, 990, y - 0.6);
    cairo_stroke(cr);
  }
}

void Panel::drawFretboard(cairo_t* cr, const PanelState& state) const {
  // Frets.
  for (int f = 1; f <= kFrets; ++f) {
    const double x = fretPos(f);
    const double t = fretTop(x) + 2.0;
    const double b = fretBottom(x) - 2.0;
    setRgb(cr, {0, 0, 0}, 0.45);
    cairo_set_line_width(cr, 2.2);
    cairo_move_to(cr, x + 0.8, t);
    cairo_line_to(cr, x + 0.8, b);
    cairo_stroke(cr);
    setRgb(cr, {0.72, 0.75, 0.78}, 0.72);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, x, t);
    cairo_line_to(cr, x, b);
    cairo_stroke(cr);
  }
  // Nut.
  setRgb(cr, {0.86, 0.84, 0.76}, 0.9);
  cairo_set_line_width(cr, 3.0);
  cairo_move_to(cr, kNutX, fretTop(kNutX) + 1);
  cairo_line_to(cr, kNutX, fretBottom(kNutX) - 1);
  cairo_stroke(cr);

  // Inlays.
  const int marked[] = {3, 5, 7, 9, 12, 15, 17, 19, 21};
  for (int m : marked) {
    const double x = (fretPos(m - 1) + fretPos(m)) * 0.5;
    const double y = (fretTop(x) + fretBottom(x)) * 0.5;
    if (m == 12) {
      setRgb(cr, {0.86, 0.82, 0.68}, 0.75);
      cairo_arc(cr, x, y - 13, 3.2, 0, 2 * kPi);
      cairo_fill(cr);
      cairo_arc(cr, x, y + 13, 3.2, 0, 2 * kPi);
      cairo_fill(cr);
    } else {
      setRgb(cr, {0.86, 0.82, 0.68}, 0.75);
      cairo_arc(cr, x, y, 3.2, 0, 2 * kPi);
      cairo_fill(cr);
    }
  }

  // Played notes.
  const Rgb accent = state.program == 0 ? kBlueHot : kAmber;
  for (int n = 28; n <= 74; ++n) {
    const float life = std::max(state.hit[n], state.active[n] ? 0.45f : 0.0f);
    if (life <= 0.01f) {
      continue;
    }
    int string = -1;
    int fret = -1;
    if (!noteToFret(n, state.program, &string, &fret)) {
      continue;
    }
    double x = kNutX + 14.0;
    if (fret > 0) {
      x = (fretPos(fret - 1) + fretPos(fret)) * 0.5;
    }
    if (fret < 0) {
      x = kNutX + 8.0;
    }
    const double y = kStringY[string];
    const double r = 8.0 + 5.0 * life;

    cairo_pattern_t* glow = cairo_pattern_create_radial(x, y, 1, x, y, r * 3.2);
    cairo_pattern_add_color_stop_rgba(glow, 0.0, accent.r, accent.g, accent.b,
                                      0.55 * life);
    cairo_pattern_add_color_stop_rgba(glow, 0.45, accent.r, accent.g, accent.b,
                                      0.18 * life);
    cairo_pattern_add_color_stop_rgba(glow, 1.0, accent.r, accent.g, accent.b,
                                      0.0);
    cairo_set_source(cr, glow);
    cairo_arc(cr, x, y, r * 3.2, 0, 2 * kPi);
    cairo_fill(cr);
    cairo_pattern_destroy(glow);

    setRgb(cr, accent, 0.25 + 0.65 * life);
    cairo_arc(cr, x, y, r, 0, 2 * kPi);
    cairo_fill(cr);
    setRgb(cr, {1, 1, 1}, 0.85 * life);
    cairo_arc(cr, x, y, std::max(2.0, r * 0.38), 0, 2 * kPi);
    cairo_fill(cr);
    if (state.active[n]) {
      setRgb(cr, {1, 1, 1}, 0.55);
      cairo_set_line_width(cr, 1.2);
      cairo_arc(cr, x, y, r + 3.0, 0, 2 * kPi);
      cairo_stroke(cr);
    }
    if (fret < 0) {
      setRgb(cr, accent, 0.9);
      text(cr, "EXT", x, y + 22, 6.5, 1, accent.r, accent.g, accent.b);
    }
  }
}

void Panel::layout(const PanelState& state) {
  widgets_.clear();
  auto tab = [&](uint32_t param, uint32_t value, double x, double y, double w,
                 double h, const char* label) {
    Widget b;
    b.kind = Kind::Tab;
    b.param = param;
    b.value = value;
    b.x = x;
    b.y = y;
    b.w = w;
    b.h = h;
    b.label = label;
    widgets_.push_back(b);
  };
  auto pill = [&](uint32_t param, double x, double y, double w, double h,
                  const char* label) {
    Widget b;
    b.kind = Kind::Pill;
    b.param = param;
    b.x = x;
    b.y = y;
    b.w = w;
    b.h = h;
    b.label = label;
    widgets_.push_back(b);
  };
  auto knob = [&](uint32_t param, double x, double y, double r,
                  const char* label) {
    Widget b;
    b.kind = Kind::Knob;
    b.param = param;
    b.x = x;
    b.y = y;
    b.r = r;
    b.label = label;
    widgets_.push_back(b);
  };
  auto button = [&](uint32_t param, uint32_t value, double x, double y,
                    double w, double h, const char* label) {
    Widget b;
    b.kind = Kind::Button;
    b.param = param;
    b.value = value;
    b.x = x;
    b.y = y;
    b.w = w;
    b.h = h;
    b.label = label;
    widgets_.push_back(b);
  };

  // Program row.
  tab(P_PROGRAM, 0, 24, 396, 86, 26, "BLUE");
  tab(P_PROGRAM, 1, 114, 396, 86, 26, "BLACK");
  pill(P_WARM, 208, 396, 66, 26, "WARM");
  pill(P_MONO, 282, 396, 66, 26, "MONO");
  if (state.program == 0) {
    pill(P_LOW_STR, 356, 396, 92, 26, "LOW STR");
  } else {
    button(P_ARTIC, 0, 456, 396, 84, 26, "PLUCK");
    button(P_ARTIC, 1, 546, 396, 84, 26, "GHOST");
    button(P_ARTIC, 2, 636, 396, 84, 26, "STACC");
    button(P_ARTIC, 3, 726, 396, 84, 26, "BTB");
    button(P_ARTIC, 4, 816, 396, 84, 26, "BTB OPEN");
  }

  // Knob row.
  const double y = 474.0;
  knob(P_SWELL, 85, y, 26, "SWELL");
  knob(P_CUTOFF, 205, y, 26, "CUTOFF");
  knob(P_RESONANCE, 325, y, 26, "RESON");
  knob(P_VIB_DEPTH, 445, y, 26, "VIB DEPTH");
  knob(P_TREMOLO, 565, y, 26, "TREMOLO");
  knob(P_UNISON, 685, y, 26, "UNISON");
  knob(P_WIDTH, 805, y, 26, "WIDTH");
  knob(P_OUTPUT, 925, y, 26, "OUTPUT");
}

void Panel::drawControls(cairo_t* cr, const Shared& shared,
                         const PanelState& state) const {
  // Faceplate.
  cairo_pattern_t* plate = cairo_pattern_create_linear(0, 360, 0, kPanelHeight);
  cairo_pattern_add_color_stop_rgb(plate, 0.0, kPanelHi.r, kPanelHi.g,
                                   kPanelHi.b);
  cairo_pattern_add_color_stop_rgb(plate, 1.0, kPanel.r, kPanel.g, kPanel.b);
  cairo_rectangle(cr, 0, 360, kPanelWidth, kPanelHeight - 360);
  cairo_set_source(cr, plate);
  cairo_fill(cr);
  cairo_pattern_destroy(plate);

  setRgb(cr, {1, 1, 1}, 0.10);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, 0, 360.5);
  cairo_line_to(cr, kPanelWidth, 360.5);
  cairo_stroke(cr);

  // Section rules.
  setRgb(cr, {1, 1, 1}, 0.06);
  cairo_move_to(cr, 24, 438.5);
  cairo_line_to(cr, 1016, 438.5);
  cairo_stroke(cr);
  text(cr, "PERFORMANCE", 85, 431, 6.8, 1, kDim.r, kDim.g, kDim.b);
  text(cr, "TONE", 265, 431, 6.8, 1, kDim.r, kDim.g, kDim.b);
  text(cr, "VIBRATO", 505, 431, 6.8, 1, kDim.r, kDim.g, kDim.b);
  text(cr, "SPACE", 745, 431, 6.8, 1, kDim.r, kDim.g, kDim.b);
  text(cr, "OUTPUT", 925, 431, 6.8, 1, kDim.r, kDim.g, kDim.b);

  // Program labels.
  text(cr, "BASS", 24, 386, 7.5, 0, kDim.r, kDim.g, kDim.b);
  text(cr, state.program == 0 ? "PICKUP · BLUE" : "ARTICULATION · KEYSWITCH",
       456, 386, 7.5, 0,
       state.program == 0 ? kBlueHot.r : kDim.r,
       state.program == 0 ? kBlueHot.g : kDim.g,
       state.program == 0 ? kBlueHot.b : kDim.b);

  // Credit and status.
  text(cr, "Samples: Karoryfer Black And Blue Basses (CC0) · Drogomir Smolken",
       24, 610, 7.0, 0, kDim.r, kDim.g, kDim.b);
  const char* status = "LIBRARY MISSING";
  Rgb statusColor = {0.95, 0.45, 0.35};
  if (state.libraryState == 1) {
    status = "LOADING…";
    statusColor = kAmber;
  } else if (state.libraryState == 2) {
    status = "READY";
    statusColor = kMint;
  }
  text(cr, status, 1016, 610, 7.0, 2, statusColor.r, statusColor.g,
       statusColor.b);
  text(cr, "v0.1.0", 1016, 598, 6.5, 2, kFaint.r, kFaint.g, kFaint.b);

  (void)shared;
}

void Panel::drawWidget(cairo_t* cr, const Widget& w, const Shared& shared,
                       const PanelState& state) const {
  const double v = shared.get(w.param);
  switch (w.kind) {
    case Kind::Knob: {
      drawKnob(cr, w, v);
      const std::string val = valueText(w.param, shared);
      text(cr, val, w.x, w.y + w.r * 1.38 + 27, 7.5, 1, kDim.r, kDim.g,
           kDim.b);
      break;
    }
    case Kind::Tab:
      drawTab(cr, w, std::fabs(v - static_cast<double>(w.value)) < 0.5);
      break;
    case Kind::Pill:
      drawPill(cr, w, v > 0.5);
      break;
    case Kind::Button:
      drawButton(cr, w, std::fabs(v - static_cast<double>(w.value)) < 0.5);
      break;
  }
  (void)state;
}

void Panel::drawKnob(cairo_t* cr, const Widget& w, double value) const {
  const double cx = w.x;
  const double cy = w.y;
  const double r = w.r;
  const Rgb accent = kBlueHot;

  setRgb(cr, kDim, 0.65);
  cairo_set_line_width(cr, 1.0);
  for (int i = 0; i <= 10; ++i) {
    const double a = knobAngle(i / 10.0);
    cairo_move_to(cr, cx + std::cos(a) * r * 1.28,
                  cy + std::sin(a) * r * 1.28);
    cairo_line_to(cr, cx + std::cos(a) * r * 1.38,
                  cy + std::sin(a) * r * 1.38);
    cairo_stroke(cr);
  }

  const double a = knobAngle(std::min(std::max(value, 0.0), 1.0));
  setRgb(cr, accent, 0.75);
  cairo_set_line_width(cr, 2.2);
  cairo_arc(cr, cx, cy, r * 1.16, knobAngle(0), a);
  cairo_stroke(cr);

  cairo_pattern_t* body = cairo_pattern_create_linear(0, cy - r, 0, cy + r);
  cairo_pattern_add_color_stop_rgb(body, 0.0, 0.20, 0.23, 0.27);
  cairo_pattern_add_color_stop_rgb(body, 0.55, 0.12, 0.14, 0.17);
  cairo_pattern_add_color_stop_rgb(body, 1.0, 0.055, 0.065, 0.080);
  cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
  cairo_set_source(cr, body);
  cairo_fill(cr);
  cairo_pattern_destroy(body);
  setRgb(cr, {0, 0, 0}, 0.55);
  cairo_set_line_width(cr, 1.2);
  cairo_stroke(cr);
  setRgb(cr, {1, 1, 1}, 0.08);
  cairo_arc(cr, cx, cy, r - 1.2, 0, 2 * kPi);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);

  cairo_set_line_width(cr, 2.4);
  setRgb(cr, accent);
  cairo_move_to(cr, cx + std::cos(a) * r * 0.26,
                cy + std::sin(a) * r * 0.26);
  cairo_line_to(cr, cx + std::cos(a) * r * 0.76,
                cy + std::sin(a) * r * 0.76);
  cairo_stroke(cr);

  text(cr, w.label, cx, cy + r * 1.38 + 15, 8.5, 1, kText.r, kText.g, kText.b);
}

void Panel::drawButton(cairo_t* cr, const Widget& w, bool lit) const {
  const Rgb base = lit ? Rgb{0.30, 0.61, 0.82} : Rgb{0.11, 0.13, 0.16};
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0, w.y + w.h);
  cairo_pattern_add_color_stop_rgb(pat, 0.0, base.r + 0.05, base.g + 0.05,
                                   base.b + 0.05);
  cairo_pattern_add_color_stop_rgb(pat, 1.0, base.r - 0.03, base.g - 0.03,
                                   base.b - 0.03);
  roundRect(cr, w.x, w.y, w.w, w.h, 4);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  setRgb(cr, lit ? Rgb{0.80, 0.94, 1.0} : Rgb{1, 1, 1}, lit ? 0.55 : 0.10);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 4);
  cairo_stroke(cr);
  text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.5, 8.2, 1,
       lit ? 0.055 : kText.r, lit ? 0.10 : kText.g, lit ? 0.13 : kText.b);
}

void Panel::drawPill(cairo_t* cr, const Widget& w, bool lit) const {
  const Rgb base = lit ? Rgb{0.90, 0.62, 0.26} : Rgb{0.10, 0.12, 0.15};
  roundRect(cr, w.x, w.y, w.w, w.h, 13);
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0, w.y + w.h);
  cairo_pattern_add_color_stop_rgb(pat, 0.0, base.r + 0.03, base.g + 0.03,
                                   base.b + 0.03);
  cairo_pattern_add_color_stop_rgb(pat, 1.0, base.r - 0.03, base.g - 0.03,
                                   base.b - 0.03);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  setRgb(cr, lit ? Rgb{1.0, 0.86, 0.62} : Rgb{1, 1, 1}, lit ? 0.6 : 0.12);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 13);
  cairo_stroke(cr);
  text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.2, 7.6, 1,
       lit ? 0.08 : kText.r, lit ? 0.09 : kText.g, lit ? 0.10 : kText.b);
}

void Panel::drawTab(cairo_t* cr, const Widget& w, bool lit) const {
  const Rgb base = lit ? Rgb{0.30, 0.61, 0.82} : Rgb{0.095, 0.115, 0.14};
  roundRect(cr, w.x, w.y, w.w, w.h, 4);
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0, w.y + w.h);
  cairo_pattern_add_color_stop_rgb(pat, 0.0, base.r + 0.04, base.g + 0.04,
                                   base.b + 0.04);
  cairo_pattern_add_color_stop_rgb(pat, 1.0, base.r - 0.02, base.g - 0.02,
                                   base.b - 0.02);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  setRgb(cr, lit ? Rgb{0.82, 0.95, 1.0} : Rgb{1, 1, 1}, lit ? 0.55 : 0.10);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 4);
  cairo_stroke(cr);
  text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.6, 8.6, 1,
       lit ? 0.055 : kText.r, lit ? 0.10 : kText.g, lit ? 0.13 : kText.b);
}

bool Panel::hitWidget(const Widget& w, double x, double y) const {
  if (w.kind == Kind::Knob) {
    const double dx = x - w.x;
    const double dy = y - w.y;
    return dx * dx + dy * dy <= w.r * w.r * 1.7;
  }
  return x >= w.x && x <= w.x + w.w && y >= w.y && y <= w.y + w.h;
}

bool Panel::pointerDown(Shared& shared, PanelState& state, double x, double y,
                        bool fine) {
  (void)fine;
  mouseX_ = x;
  mouseY_ = y;
  layout(state);
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  const double t = std::chrono::duration<double>(now).count();
  for (const Widget& w : widgets_) {
    if (!hitWidget(w, x, y)) {
      continue;
    }
    if (w.kind == Kind::Knob) {
      const bool twice =
          w.param == lastClickParam_ && (t - lastClickTime_) < 0.35;
      lastClickParam_ = twice ? 0xffffffffu : w.param;
      lastClickTime_ = t;
      if (twice) {
        shared.set(w.param, kParamSpecs[w.param].def);
        return true;
      }
      dragParam_ = static_cast<int>(w.param);
      dragStartY_ = y;
      dragStartValue_ = shared.get(w.param);
      return false;
    }
    if (w.kind == Kind::Tab) {
      shared.set(w.param, static_cast<double>(w.value));
    } else if (w.kind == Kind::Button) {
      shared.set(w.param, static_cast<double>(w.value));
    } else {
      shared.set(w.param, shared.get(w.param) > 0.5 ? 0.0 : 1.0);
    }
    return true;
  }
  return false;
}

bool Panel::pointerMove(Shared& shared, PanelState& state, double x, double y,
                        bool fine) {
  (void)state;
  mouseX_ = x;
  mouseY_ = y;
  if (dragParam_ < 0) {
    return false;
  }
  const double range = fine ? 900.0 : 180.0;
  double v = dragStartValue_ + (dragStartY_ - y) / range;
  v = std::min(1.0, std::max(0.0, v));
  shared.set(static_cast<uint32_t>(dragParam_), v);
  return true;
}

void Panel::pointerUp() { dragParam_ = -1; }

void Panel::drawValueBubble(cairo_t* cr, uint32_t param, double value) const {
  const char* name = kParamSpecs[param].name;
  char buf[48];
  switch (param) {
    case P_PROGRAM:
      std::snprintf(buf, sizeof(buf), "%s",
                    kProgramLabels[std::clamp(static_cast<int>(value + 0.5), 0, 1)]);
      break;
    case P_ARTIC:
      std::snprintf(buf, sizeof(buf), "%s",
                    kArticLabels[std::clamp(static_cast<int>(value + 0.5), 0, 4)]);
      break;
    case P_WARM:
    case P_MONO:
    case P_LOW_STR:
      std::snprintf(buf, sizeof(buf), "%s", value > 0.5 ? "On" : "Off");
      break;
    case P_OUTPUT: {
      const double db = 20.0 * std::log10(outputGain(static_cast<float>(value)));
      std::snprintf(buf, sizeof(buf), "%+.1f dB", db);
      break;
    }
    default:
      std::snprintf(buf, sizeof(buf), "%d%%",
                    static_cast<int>(value * 100.0 + 0.5));
      break;
  }
  const double w = 132.0;
  const double h = 34.0;
  const double x = std::clamp(mouseX_ + 14.0, 6.0, kPanelWidth - w - 6.0);
  const double y = std::clamp(mouseY_ - h - 16.0, 6.0, kPanelHeight - h - 6.0);
  roundRect(cr, x, y, w, h, 5);
  setRgb(cr, {0.03, 0.04, 0.05}, 0.97);
  cairo_fill(cr);
  setRgb(cr, kBlueHot, 0.55);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, x + 0.5, y + 0.5, w - 1, h - 1, 5);
  cairo_stroke(cr);
  text(cr, name, x + 8, y + 12, 7.2, 0, kDim.r, kDim.g, kDim.b);
  text(cr, buf, x + 8, y + 25, 9.2, 0, kText.r, kText.g, kText.b);
}

std::vector<Panel::Rect> Panel::widgetRects() const {
  std::vector<Rect> r;
  r.reserve(widgets_.size());
  for (const Widget& w : widgets_) {
    if (w.kind == Kind::Knob) {
      r.push_back({w.x - w.r, w.y - w.r, w.r * 2, w.r * 2});
    } else {
      r.push_back({w.x, w.y, w.w, w.h});
    }
  }
  return r;
}

} // namespace suite
