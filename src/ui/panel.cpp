// Suite Bass — panel.cpp
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/panel.hpp"

#include "keyswitch.hpp"
#include "version.hpp"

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

// Keyswitch help card geometry (panel coordinates).
constexpr double kKsCardX = 170.0;
constexpr double kKsCardY = 82.0;
constexpr double kKsCardW = 700.0;
constexpr double kKsCardH = 416.0;
constexpr double kKsCloseX = 780.0;
constexpr double kKsCloseY = 452.0;
constexpr double kKsCloseW = 70.0;
constexpr double kKsCloseH = 28.0;

// Header preset strip geometry.
constexpr double kPresetPrevX = 330.0;
constexpr double kPresetPrevY = 22.0;
constexpr double kPresetPrevW = 24.0;
constexpr double kPresetPrevH = 24.0;
constexpr double kPresetNextX = 606.0;
constexpr double kPresetNextY = 22.0;
constexpr double kPresetNextW = 24.0;
constexpr double kPresetNextH = 24.0;
constexpr double kPresetBrowseX = 646.0;
constexpr double kPresetBrowseY = 22.0;
constexpr double kPresetBrowseW = 84.0;
constexpr double kPresetBrowseH = 24.0;
constexpr double kPresetNameX = 360.0;
constexpr double kPresetNameY = 22.0;
constexpr double kPresetNameW = 240.0;
constexpr double kPresetNameH = 24.0;
constexpr double kLegatoX = 740.0;
constexpr double kLegatoY = 22.0;
constexpr double kLegatoW = 100.0;
constexpr double kLegatoH = 24.0;
constexpr double kAltPickX = 850.0;
constexpr double kAltPickY = 22.0;
constexpr double kAltPickW = 100.0;
constexpr double kAltPickH = 24.0;

// Preset browser card geometry.
constexpr double kPresetCardX = 180.0;
constexpr double kPresetCardY = 70.0;
constexpr double kPresetCardW = 680.0;
constexpr double kPresetCardH = 430.0;
constexpr double kPresetCloseX = 780.0;
constexpr double kPresetCloseY = 450.0;
constexpr double kPresetCloseW = 60.0;
constexpr double kPresetCloseH = 28.0;

struct Preset {
  const char* name;
  const char* description;
  int program;
  int warm;
  int mono;
  int artic;
  double swell;
  double cutoff;
  double resonance;
  double vibDepth;
  double vibSpeed;
  double tremolo;
  double unison;
  double width;
  double output;
};

constexpr int kPresetCount = 6;
constexpr Preset kPresets[kPresetCount] = {
    {"BLUE MONO", "Tight mono, picked bridge", 0, 0, 1, 0,
     0.00, 0.92, 0.10, 0.00, 0.50, 0.00, 0.00, 0.50, 0.72},
    {"BLUE MONO WARM", "Mono, warm pickup", 0, 1, 1, 0,
     0.05, 0.80, 0.18, 0.00, 0.50, 0.00, 0.00, 0.50, 0.70},
    {"BLUE PICK SPACE", "Wide unison pick", 0, 0, 0, 0,
     0.18, 0.72, 0.30, 0.22, 0.38, 0.08, 0.35, 0.82, 0.68},
    {"BLACK MONO", "Fingerstyle mono", 1, 0, 1, 0,
     0.00, 0.92, 0.12, 0.00, 0.50, 0.00, 0.00, 0.50, 0.72},
    {"BLACK MONO WARM", "Mono, warm neck", 1, 1, 1, 0,
     0.05, 0.78, 0.22, 0.00, 0.50, 0.00, 0.00, 0.50, 0.70},
    {"BLACK GHOST SPACE", "Ghosted, wide and tremolo", 1, 0, 0, 1,
     0.15, 0.68, 0.35, 0.18, 0.32, 0.12, 0.40, 0.85, 0.66},
};

struct RowRect {
  double x, y, w, h;
};

RowRect presetRowRect(int index) {
  const int col = index / 3;
  const int row = index % 3;
  return {col == 0 ? 210.0 : 550.0, 188.0 + row * 60.0, 300.0, 54.0};
}

bool inRect(double x, double y, double rx, double ry, double rw, double rh) {
  return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

const Rgb kText{0.86, 0.90, 0.94};
const Rgb kDim{0.47, 0.53, 0.60};
const Rgb kFaint{0.26, 0.30, 0.35};
const Rgb kBlue{0.42, 0.68, 0.92};
const Rgb kBlueHot{0.55, 0.82, 1.0};
const Rgb kAmber{0.95, 0.67, 0.30};
const Rgb kMint{0.35, 0.88, 0.66};
const Rgb kPanel{0.017, 0.020, 0.026};
const Rgb kPanelHi{0.034, 0.039, 0.049};

constexpr double kBodyX = 42.0;
constexpr double kBodyY = 74.0;
constexpr double kBodyW = 292.0;
constexpr double kBodyH = 278.0;
// Neck runs from the body (left) to the headstock (right). The nut is at the
// headstock end, so fret spacing is widest by the nut and narrows toward the
// body, exactly like a real bass.
constexpr double kBridgeX = 106.0;
constexpr double kNutX = 850.0;
constexpr double kFretBodyX = 340.0;
constexpr double kFretTopBody = 202.0;
constexpr double kFretBotBody = 278.0;
constexpr double kFretTopNut = 216.0;
constexpr double kFretBotNut = 264.0;
constexpr double kStringBridge[5] = {198.0, 218.0, 238.0, 258.0, 278.0};
constexpr double kStringNut[5] = {226.0, 234.0, 242.0, 250.0, 258.0};
constexpr int kOpenKey[5] = {23, 28, 33, 38, 43};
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
  return kNutX - (kNutX - kFretBodyX) * (1.0 - f) / (1.0 - end);
}

double fretTop(double x) {
  const double t = std::clamp((x - kFretBodyX) / (kNutX - kFretBodyX), 0.0, 1.0);
  return kFretTopBody + (kFretTopNut - kFretTopBody) * t;
}

double fretBottom(double x) {
  const double t = std::clamp((x - kFretBodyX) / (kNutX - kFretBodyX), 0.0, 1.0);
  return kFretBotBody + (kFretBotNut - kFretBotBody) * t;
}

// Both photographs are aligned by their fretboard: the body end maps to the
// same point, the nut maps to the same point, and the neck is made horizontal.
struct PhotoView {
  double nutX, nutY;
  double scale, angle, tx, ty;
};

PhotoView photoView(int program) {
  PhotoView v{};
  // The two illustrations are pinned to the same nut target, scale and neck
  // angle. Only their source-image nut coordinates differ.
  v.nutX = program == 0 ? 1124.0 : 1196.0;
  v.nutY = program == 0 ? 358.2 : 354.2;
  v.scale = 0.95;
  v.angle = 0.0195;
  v.tx = 975.0;
  v.ty = 225.0;
  return v;
}

struct PhotoCal {
  double nutX;   // centre of the nut, in source-image pixels
  double bodyX;  // centre of the last fret wire
  int frets;
  double strNutX;   // endpoints of the straight string lines
  double strBodyX;
  double nutY[5];   // indexed low B (top row) -> G (bottom row)
  double bodyY[5];
  double wire[22];  // [0] = nut, [frets] = last fret wire
};

const PhotoCal& photoCal(int program) {
  static const PhotoCal blue{
      1124.0, 491.0, 20, 1124.0, 491.0,
      {336.2, 348.1, 358.4, 368.0, 380.4},
      {334.9, 351.4, 368.1, 384.8, 402.4},
      {1124.0, 1072.0, 1019.0, 974.0, 934.0, 892.0, 852.0, 816.0,
       785.0, 751.0, 720.0, 691.0, 665.0, 638.0, 614.0, 592.0, 567.0,
       546.0, 528.0, 509.0, 491.0}};
  static const PhotoCal black{
      1196.0, 562.0, 21, 1196.0, 562.0,
      {334.6, 343.3, 353.1, 363.0, 377.0},
      {333.9, 351.3, 369.0, 386.1, 403.4},
      {1196.0, 1152.0, 1106.0, 1062.0, 1019.0, 979.0, 942.0, 905.0,
       871.0, 838.0, 808.0, 779.0, 751.0, 725.0, 701.0, 678.0, 656.0,
       635.0, 616.0, 597.0, 579.0, 562.0}};
  return program == 0 ? blue : black;
}

// String 0 is the low B at the bottom, string 4 the high G at the top.
double stringY(int string, double x) {
  if (string < 0 || string > 4) {
    return 240.0;
  }
  const double t =
      std::clamp((x - kBridgeX) / (kNutX - kBridgeX), 0.0, 1.0);
  return kStringBridge[string] +
         (kStringNut[string] - kStringBridge[string]) * t;
}

const char* const kNoteNames[12] = {"C",  "C#", "D",  "D#", "E",  "F",
                                    "F#", "G",  "G#", "A",  "A#", "B"};

} // namespace

std::string Panel::noteName(int key) {
  const int sounding = key;
  const int pc = ((sounding % 12) + 12) % 12;
  const int oct = sounding / 12 - 1;
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%s%d", kNoteNames[pc], oct);
  return buf;
}

bool Panel::noteToFret(int key, int program, int* string, int* fret) {
  if (key < 23) {
    if (program == 0 && key >= 16) {
      *string = 0;
      *fret = -1;
      return true;
    }
    return false;
  }
  int best = 99;
  int bestString = -1;
  const int maxFret = program == 0 ? 20 : 21;
  for (int s = 0; s < 5; ++s) {
    const int f = key - kOpenKey[s];
    if (f >= 0 && f <= maxFret && f < best) {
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
  if (rasaFont_) {
    cairo_font_face_destroy(rasaFont_);
  }
  if (ftFace_) {
    FT_Done_Face(static_cast<FT_Face>(ftFace_));
  }
  if (rasaFtFace_) {
    FT_Done_Face(static_cast<FT_Face>(rasaFtFace_));
  }
  if (ft_) {
    FT_Done_FreeType(static_cast<FT_Library>(ft_));
  }
  if (grain_) {
    cairo_surface_destroy(grain_);
  }
  if (bluePhoto_) {
    cairo_surface_destroy(bluePhoto_);
  }
  if (blackPhoto_) {
    cairo_surface_destroy(blackPhoto_);
  }
  if (blueShadow_) cairo_surface_destroy(blueShadow_);
  if (blackShadow_) cairo_surface_destroy(blackShadow_);
  if (blueRim_) cairo_surface_destroy(blueRim_);
  if (blackRim_) cairo_surface_destroy(blackRim_);
}

void Panel::loadFont(const std::string& dir) {
  FT_Library lib = nullptr;
  if (FT_Init_FreeType(&lib) != 0) {
    return;
  }
  FT_Face face = nullptr;
  if (FT_New_Face(lib, (dir + "/Jost-ExtraBold.ttf").c_str(), 0, &face) !=
      0) {
    FT_Done_FreeType(lib);
    return;
  }
  FT_Face rasa = nullptr;
  if (FT_New_Face(lib, (dir + "/Rasa-Bold.ttf").c_str(), 0, &rasa) != 0) {
    rasa = nullptr;
  }
  cairo_font_face_t* cf = cairo_ft_font_face_create_for_ft_face(face, 0);
  cairo_font_face_t* rf =
      rasa ? cairo_ft_font_face_create_for_ft_face(rasa, 0) : nullptr;
  if (font_) {
    cairo_font_face_destroy(font_);
  }
  if (rasaFont_) {
    cairo_font_face_destroy(rasaFont_);
  }
  if (ftFace_) {
    FT_Done_Face(static_cast<FT_Face>(ftFace_));
  }
  if (rasaFtFace_) {
    FT_Done_Face(static_cast<FT_Face>(rasaFtFace_));
  }
  if (ft_) {
    FT_Done_FreeType(static_cast<FT_Library>(ft_));
  }
  ft_ = lib;
  ftFace_ = face;
  rasaFtFace_ = rasa;
  font_ = cf;
  rasaFont_ = rf;
}

namespace {
cairo_surface_t* loadSurface(const std::string& path) {
  cairo_surface_t* s = cairo_image_surface_create_from_png(path.c_str());
  if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(s);
    return nullptr;
  }
  return s;
}
} // namespace

void Panel::loadImages(const std::string& dir) {
  cairo_surface_t* blue = loadSurface(dir + "/blue_bass.png");
  cairo_surface_t* black = loadSurface(dir + "/black_bass.png");
  cairo_surface_t* blueShadow = loadSurface(dir + "/blue_shadow.png");
  cairo_surface_t* blackShadow = loadSurface(dir + "/black_shadow.png");
  cairo_surface_t* blueRim = loadSurface(dir + "/blue_rim.png");
  cairo_surface_t* blackRim = loadSurface(dir + "/black_rim.png");
  if (bluePhoto_) cairo_surface_destroy(bluePhoto_);
  if (blackPhoto_) cairo_surface_destroy(blackPhoto_);
  if (blueShadow_) cairo_surface_destroy(blueShadow_);
  if (blackShadow_) cairo_surface_destroy(blackShadow_);
  if (blueRim_) cairo_surface_destroy(blueRim_);
  if (blackRim_) cairo_surface_destroy(blackRim_);
  bluePhoto_ = blue;
  blackPhoto_ = black;
  blueShadow_ = blueShadow;
  blackShadow_ = blackShadow;
  blueRim_ = blueRim;
  blackRim_ = blackRim;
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

void Panel::textRasa(cairo_t* cr, const char* s, double x, double y,
                     double size, int align, double r, double g,
                     double b) const {
  cairo_set_font_face(cr, rasaFont_ ? rasaFont_ : font_);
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
  state.legato = std::clamp(static_cast<int>(shared.get(P_LEGATO) + 0.5), 0, 3);
  state.altPick = std::clamp(static_cast<int>(shared.get(P_ALT_PICK) + 0.5), 0, 3);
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
      // A new note should visually clear old, already-released notes almost
      // immediately so a fast phrase does not leave a cloud of dots behind.
      for (int m = 0; m < 128; ++m) {
        if (m != n && !state.active[m]) {
          state.hit[m] *= 0.35f;
        }
      }
      state.hit[n] = 1.0f;
      state.hitVel[n] = shared.noteVelocity(n) / 127.0f;
      state.lastNote = n;
      state.lastNoteLife = 1.0f;
    } else if (on) {
      // Let the initial flash decay back to the held-note level. A retrigger
      // resets it to 1.0, giving repeated notes a visible pulse.
      state.hit[n] = std::max(0.45f, state.hit[n] - 0.12f);
    } else {
      // Released notes fade quickly.
      state.hit[n] = std::max(0.0f, state.hit[n] - 0.30f);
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
  accentProgram_ = state.program;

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
  if (state.keyswitchHelp) {
    drawKeyswitchHelp(cr, state);
  } else if (state.presetOpen) {
    drawPresetBrowser(cr, state);
  }
}

void Panel::applyPreset(Shared& shared, PanelState& state, int index) const {
  if (index < 0 || index >= kPresetCount) {
    return;
  }
  for (uint32_t p = 0; p < P_COUNT; ++p) {
    shared.set(p, kParamSpecs[p].def);
  }
  const Preset& pr = kPresets[index];
  shared.set(P_PROGRAM, pr.program);
  shared.set(P_WARM, pr.warm);
  shared.set(P_MONO, pr.mono);
  shared.set(P_ARTIC, pr.artic);
  shared.set(P_SWELL, pr.swell);
  shared.set(P_CUTOFF, pr.cutoff);
  shared.set(P_RESONANCE, pr.resonance);
  shared.set(P_VIB_DEPTH, pr.vibDepth);
  shared.set(P_VIB_SPEED, pr.vibSpeed);
  shared.set(P_TREMOLO, pr.tremolo);
  shared.set(P_UNISON, pr.unison);
  shared.set(P_WIDTH, pr.width);
  shared.set(P_OUTPUT, pr.output);
  state.preset = index;
  state.presetEdited = false;
  state.presetOpen = false;
  state.keyswitchHelp = false;
}

void Panel::drawHeader(cairo_t* cr, const Shared&, const PanelState& state) const {
  cairo_pattern_t* bar = cairo_pattern_create_linear(0, 0, 0, 56);
  cairo_pattern_add_color_stop_rgb(bar, 0.0, 0.040, 0.045, 0.056);
  cairo_pattern_add_color_stop_rgb(bar, 1.0, 0.015, 0.018, 0.024);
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
  roundRect(cr, 18, 12, 3, 30, 1.5);
  cairo_fill(cr);

  // Preset browser strip.
  {
    const bool valid = state.preset >= 0 && state.preset < kPresetCount;
    const int presetProgram =
        valid ? kPresets[state.preset].program : state.program;
    const Rgb pAccent = presetProgram == 0 ? kBlueHot : kAmber;
    text(cr, "PRESET", 300, 20, 6.5, 0, kDim.r, kDim.g, kDim.b);
    auto headerButton = [&](double x, double y, double w, double h,
                            const char* label, double size) {
      roundRect(cr, x, y, w, h, 4);
      cairo_pattern_t* pat = cairo_pattern_create_linear(0, y, 0, y + h);
      cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.105, 0.100, 0.092);
      cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.052, 0.050, 0.048);
      cairo_set_source(cr, pat);
      cairo_fill(cr);
      cairo_pattern_destroy(pat);
      setRgb(cr, pAccent, 0.34);
      cairo_set_line_width(cr, 1.0);
      roundRect(cr, x + 0.5, y + 0.5, w - 1, h - 1, 4);
      cairo_stroke(cr);
      text(cr, label, x + w * 0.5, y + h * 0.5 + (size > 9 ? 4.5 : 3.0),
           size, 1, kText.r, kText.g, kText.b);
    };
    headerButton(kPresetPrevX, kPresetPrevY, kPresetPrevW, kPresetPrevH, "<",
                 13.0);
    headerButton(kPresetNextX, kPresetNextY, kPresetNextW, kPresetNextH, ">",
                 13.0);
    roundRect(cr, kPresetNameX, kPresetNameY, kPresetNameW, kPresetNameH,
              4);
    setRgb(cr, {0.045, 0.048, 0.055}, 1.0);
    cairo_fill(cr);
    setRgb(cr, pAccent, 0.38);
    cairo_set_line_width(cr, 1.0);
    roundRect(cr, kPresetNameX + 0.5, kPresetNameY + 0.5,
              kPresetNameW - 1, kPresetNameH - 1, 4);
    cairo_stroke(cr);
    std::string presetName =
        valid ? kPresets[state.preset].name : std::string("INIT");
    if (valid && state.presetEdited) {
      presetName += " *";
    }
    text(cr, presetName, 480, 38.5, 10.0, 1,
         valid ? kText.r : kDim.r, valid ? kText.g : kDim.g,
         valid ? kText.b : kDim.b);
    headerButton(kPresetBrowseX, kPresetBrowseY, kPresetBrowseW,
                 kPresetBrowseH, "PRESETS", 7.6);
    static const char* const kLegatoNames[4] = {
        "LEGATO OFF", "LEGATO SLIDE", "LEGATO HAMMER", "LEGATO AUTO"};
    headerButton(kLegatoX, kLegatoY, kLegatoW, kLegatoH,
                 kLegatoNames[std::clamp(state.legato, 0, 3)], 7.6);
    static const char* const kAltNames[4] = {
        "ALT PICK OFF", "ALT PICK 1/8", "ALT PICK 1/16", "ALT PICK 1/32"};
    headerButton(kAltPickX, kAltPickY, kAltPickW, kAltPickH,
                 kAltNames[std::clamp(state.altPick, 0, 3)], 7.6);
  }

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

  if ((state.program == 0 && bluePhoto_) ||
      (state.program == 1 && blackPhoto_)) {
    drawPhotoStage(cr, state);
  } else {
    drawBass(cr, state);
    drawFretboard(cr, state);
  }

  // Program badge. A soft dark wash keeps the label legible over light
  // finishes without hiding the instrument artwork.
  {
    cairo_pattern_t* wash = cairo_pattern_create_linear(0, 0, 240, 0);
    cairo_pattern_add_color_stop_rgba(wash, 0.0, 0.01, 0.02, 0.03, 0.62);
    cairo_pattern_add_color_stop_rgba(wash, 0.65, 0.01, 0.02, 0.03, 0.22);
    cairo_pattern_add_color_stop_rgba(wash, 1.0, 0.01, 0.02, 0.03, 0.0);
    cairo_set_source(cr, wash);
    cairo_rectangle(cr, 0, 68, 240, 46);
    cairo_fill(cr);
    cairo_pattern_destroy(wash);
  }
  const char* bass = state.program == 0 ? "BLUE BASS" : "BLACK BASS";
  const char* style = state.program == 0 ? "PICK · BRIDGE PICKUP"
                                         : "FINGER · NECK PICKUP";
  setRgb(cr, state.program == 0 ? kBlueHot : kAmber, 0.9);
  textRasa(cr, bass, 26, 86, 12.5, 0,
           state.program == 0 ? kBlueHot.r : kAmber.r,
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

void Panel::drawPhotoStage(cairo_t* cr, const PanelState& state) const {
  cairo_surface_t* img = state.program == 0 ? bluePhoto_ : blackPhoto_;
  cairo_surface_t* shadow =
      state.program == 0 ? blueShadow_ : blackShadow_;
  cairo_surface_t* rim = state.program == 0 ? blueRim_ : blackRim_;
  if (!img) {
    return;
  }
  const PhotoView v = photoView(state.program);

  cairo_save(cr);
  cairo_rectangle(cr, 0, 56, kPanelWidth, 304);
  cairo_clip(cr);

  auto applyView = [&]() {
    cairo_translate(cr, v.tx, v.ty);
    cairo_rotate(cr, v.angle);
    cairo_scale(cr, v.scale, v.scale);
    cairo_translate(cr, -v.nutX, -v.nutY);
  };
  auto blit = [&](cairo_surface_t* s, double dx, double dy) {
    if (!s) return;
    cairo_save(cr);
    cairo_translate(cr, dx, dy);
    applyView();
    cairo_set_source_surface(cr, s, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint(cr);
    cairo_restore(cr);
  };

  blit(shadow, 6.0, 8.0);
  blit(rim, 0.0, 0.0);
  blit(img, 0.0, 0.0);

  cairo_pattern_t* fade = cairo_pattern_create_linear(0, 300, 0, 360);
  cairo_pattern_add_color_stop_rgba(fade, 0.0, 0.015, 0.022, 0.032, 0.0);
  cairo_pattern_add_color_stop_rgba(fade, 1.0, 0.025, 0.032, 0.045, 0.95);
  cairo_set_source(cr, fade);
  cairo_rectangle(cr, 0, 300, kPanelWidth, 60);
  cairo_fill(cr);
  cairo_pattern_destroy(fade);
  cairo_restore(cr);

  drawPhotoDots(cr, state);
}

bool Panel::photoDotCenter(const PanelState& state, int note, double* x,
                           double* y) const {
  int string = -1;
  int fret = -1;
  if (!noteToFret(note, state.program, &string, &fret)) {
    return false;
  }
  const PhotoCal& cal = photoCal(state.program);
  const PhotoView view = photoView(state.program);
  double px = 0.0;
  if (fret > 0) {
    // Sit exactly in the middle of the measured fret wire pair.
    px = (cal.wire[fret - 1] + cal.wire[fret]) * 0.5;
  } else if (fret <= 0) {
    // Open strings (fret 0) and the blue bass's extended low notes dot on
    // the nut itself.
    px = cal.nutX;
  } else {
    return false;
  }
  // Each string is a straight line in the source illustration; interpolate
  // its own measured row instead of assuming equal spacing.
  const double t = (px - cal.strNutX) / (cal.strBodyX - cal.strNutX);
  const double py =
      cal.nutY[string] + (cal.bodyY[string] - cal.nutY[string]) * t;
  const double dx = px - view.nutX;
  const double dy = py - view.nutY;
  const double ca = std::cos(view.angle);
  const double sa = std::sin(view.angle);
  *x = view.tx + view.scale * (ca * dx - sa * dy);
  *y = view.ty + view.scale * (sa * dx + ca * dy);
  return true;
}

void Panel::drawPhotoDots(cairo_t* cr, const PanelState& state) const {
  const Rgb accent = state.program == 0 ? kBlueHot : kAmber;
  for (int n = 16; n <= 64; ++n) {
    const float life = std::max(state.hit[n], state.active[n] ? 0.45f : 0.0f);
    if (life <= 0.01f) {
      continue;
    }
    int string = -1;
    int fret = -1;
    if (!noteToFret(n, state.program, &string, &fret)) {
      continue;
    }
    double x = 0.0;
    double y = 0.0;
    if (!photoDotCenter(state, n, &x, &y)) {
      continue;
    }
    const bool open = fret <= 0;
    const double base =
        (state.program == 0 ? 4.2 : 3.4) * (open ? 0.86 : 1.0);
    const double grow =
        (state.program == 0 ? 2.0 : 1.6) * (open ? 0.75 : 1.0);
    const double r = base + grow * life;
    const double glowRadius = std::max(8.0, r * (open ? 2.5 : 3.4));

    cairo_pattern_t* glow =
        cairo_pattern_create_radial(x, y, 1, x, y, glowRadius);
    cairo_pattern_add_color_stop_rgba(
        glow, 0.0, accent.r, accent.g, accent.b,
        0.55 * life * (open ? 0.62 : 1.0));
    cairo_pattern_add_color_stop_rgba(
        glow, 0.45, accent.r, accent.g, accent.b,
        0.16 * life * (open ? 0.62 : 1.0));
    cairo_pattern_add_color_stop_rgba(glow, 1.0, accent.r, accent.g, accent.b,
                                      0.0);
    cairo_set_source(cr, glow);
    cairo_arc(cr, x, y, glowRadius, 0, 2 * kPi);
    cairo_fill(cr);
    cairo_pattern_destroy(glow);

    // A thin dark halo keeps adjacent open-string dots readable when several
    // notes share the nut.
    setRgb(cr, {0.008, 0.012, 0.020}, 0.62);
    cairo_set_line_width(cr, 1.3);
    cairo_arc(cr, x, y, r + 1.0, 0, 2 * kPi);
    cairo_stroke(cr);

    setRgb(cr, accent, 0.25 + 0.7 * life);
    cairo_arc(cr, x, y, r, 0, 2 * kPi);
    cairo_fill(cr);
    setRgb(cr, {1, 1, 1}, 0.85 * life);
    cairo_arc(cr, x, y, std::max(1.2, r * 0.38), 0, 2 * kPi);
    cairo_fill(cr);
    if (state.active[n]) {
      setRgb(cr, {1, 1, 1}, 0.55);
      cairo_set_line_width(cr, 1.0);
      cairo_arc(cr, x, y, r + 2.0, 0, 2 * kPi);
      cairo_stroke(cr);
    }
    if (fret < 0) {
      setRgb(cr, accent, 0.9);
      text(cr, "EXT", x, y + 14, 6.0, 1, accent.r, accent.g, accent.b);
    }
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
  cairo_move_to(cr, 300, 96);
  cairo_curve_to(cr, 332, 100, 346, 126, 340, 154);
  cairo_curve_to(cr, 334, 174, 318, 186, 300, 192);
  cairo_curve_to(cr, 312, 214, 318, 242, 314, 266);
  cairo_curve_to(cr, 330, 280, 344, 310, 338, 332);
  cairo_curve_to(cr, 332, 352, 314, 362, 292, 360);
  cairo_curve_to(cr, 276, 358, 260, 344, 250, 330);
  cairo_curve_to(cr, 220, 352, 160, 362, 112, 348);
  cairo_curve_to(cr, 58, 334, 28, 296, 26, 248);
  cairo_curve_to(cr, 24, 196, 38, 144, 72, 112);
  cairo_curve_to(cr, 112, 78, 190, 68, 250, 78);
  cairo_curve_to(cr, 278, 83, 294, 89, 300, 96);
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
  cairo_move_to(cr, 300, 96);
  cairo_curve_to(cr, 332, 100, 346, 126, 340, 154);
  cairo_curve_to(cr, 334, 174, 318, 186, 300, 192);
  cairo_curve_to(cr, 312, 214, 318, 242, 314, 266);
  cairo_curve_to(cr, 330, 280, 344, 310, 338, 332);
  cairo_curve_to(cr, 332, 352, 314, 362, 292, 360);
  cairo_curve_to(cr, 276, 358, 260, 344, 250, 330);
  cairo_curve_to(cr, 220, 352, 160, 362, 112, 348);
  cairo_curve_to(cr, 58, 334, 28, 296, 26, 248);
  cairo_curve_to(cr, 24, 196, 38, 144, 72, 112);
  cairo_curve_to(cr, 112, 78, 190, 68, 250, 78);
  cairo_curve_to(cr, 278, 83, 294, 89, 300, 96);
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
  cairo_move_to(cr, 300, 102);
  cairo_curve_to(cr, 328, 106, 340, 129, 334, 154);
  cairo_curve_to(cr, 329, 172, 315, 183, 298, 189);
  cairo_curve_to(cr, 308, 214, 313, 242, 309, 266);
  cairo_curve_to(cr, 324, 281, 338, 310, 332, 331);
  cairo_curve_to(cr, 327, 348, 312, 356, 293, 355);
  cairo_curve_to(cr, 278, 353, 263, 341, 253, 327);
  cairo_curve_to(cr, 221, 349, 161, 356, 114, 343);
  cairo_curve_to(cr, 63, 329, 34, 294, 32, 248);
  cairo_curve_to(cr, 30, 197, 43, 148, 76, 117);
  cairo_curve_to(cr, 115, 85, 190, 74, 249, 84);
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
  roundRect(cr, 90, 196, 24, 86, 4);
  cairo_fill(cr);
  setRgb(cr, {0.62, 0.66, 0.70}, 0.9);
  roundRect(cr, 94, 202, 16, 74, 3);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  for (int i = 0; i < 2; ++i) {
    const double px = 166.0 + i * 58.0;
    setRgb(cr, {0.045, 0.05, 0.06});
    roundRect(cr, px, 204, 24, 72, 5);
    cairo_fill(cr);
    setRgb(cr, {0.62, 0.68, 0.76}, 0.55);
    cairo_set_line_width(cr, 1.0);
    roundRect(cr, px + 0.5, 204.5, 23, 71, 5);
    cairo_stroke(cr);
    setRgb(cr, {0.58, 0.62, 0.68}, 0.65);
    for (int pole = 0; pole < 5; ++pole) {
      cairo_arc(cr, px + 12, 214 + pole * 12, 1.7, 0, 2 * kPi);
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
  cairo_move_to(cr, 300, 196);
  cairo_line_to(cr, 850, 210);
  cairo_line_to(cr, 850, 270);
  cairo_line_to(cr, 300, 284);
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
  cairo_move_to(cr, 340, 202);
  cairo_line_to(cr, 850, 216);
  cairo_line_to(cr, 850, 264);
  cairo_line_to(cr, 340, 278);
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
  cairo_move_to(cr, 850, 210);
  cairo_curve_to(cr, 890, 206, 936, 212, 972, 220);
  cairo_curve_to(cr, 996, 226, 996, 254, 972, 260);
  cairo_curve_to(cr, 936, 268, 890, 272, 850, 270);
  cairo_close_path(cr);
  cairo_pattern_t* hs = cairo_pattern_create_linear(850, 210, 996, 260);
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
    const double tx = 872 + i * 20.0;
    const double ty = (i % 2 == 0) ? 218.0 : 256.0;
    setRgb(cr, {0.10, 0.11, 0.13});
    cairo_arc(cr, tx, ty, 4.6, 0, 2 * kPi);
    cairo_fill(cr);
    setRgb(cr, {0.72, 0.76, 0.80}, 0.9);
    cairo_arc(cr, tx, ty, 3.0, 0, 2 * kPi);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
  }
  setRgb(cr, {0.08, 0.09, 0.10}, 0.9);
  roundRect(cr, 890, 232, 34, 12, 3);
  cairo_fill(cr);

  // Strings over the body, the tapering neck and the headstock.
  for (int i = 0; i < 5; ++i) {
    const double yb = kStringBridge[i];
    const double yn = kStringNut[i];
    const double w = 2.5 - i * 0.32;
    auto stringPath = [&](double dy) {
      cairo_new_path(cr);
      cairo_move_to(cr, kBridgeX, yb + dy);
      cairo_line_to(cr, kNutX, yn + dy);
      cairo_line_to(cr, 1000, yn + dy);
    };
    setRgb(cr, {0, 0, 0}, 0.55);
    cairo_set_line_width(cr, w + 1.4);
    stringPath(0.8);
    cairo_stroke(cr);
    setRgb(cr, {0.78, 0.82, 0.86}, 0.9);
    cairo_set_line_width(cr, w);
    stringPath(0.0);
    cairo_stroke(cr);
    setRgb(cr, {1, 1, 1}, 0.45);
    cairo_set_line_width(cr, std::max(0.6, w * 0.35));
    stringPath(-0.6);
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
  for (int n = 16; n <= 64; ++n) {
    const float life = std::max(state.hit[n], state.active[n] ? 0.45f : 0.0f);
    if (life <= 0.01f) {
      continue;
    }
    int string = -1;
    int fret = -1;
    if (!noteToFret(n, state.program, &string, &fret)) {
      continue;
    }
    double x = kNutX;
    if (fret > 0) {
      x = (fretPos(fret - 1) + fretPos(fret)) * 0.5;
    }
    if (fret < 0) {
      x = kNutX + 16.0 + (22 - n) * 8.0;
    }
    const double y = stringY(string, x);
    const double r = 7.0 + 4.0 * life;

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
  auto help = [&](double x, double y, double w, double h, const char* label) {
    Widget b;
    b.kind = Kind::Help;
    b.param = 0xffffffffu;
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
    help(456, 396, 108, 26, "KEYSWITCHES");
  } else {
    button(P_ARTIC, 0, 456, 396, 84, 26, "PLUCK");
    button(P_ARTIC, 1, 546, 396, 84, 26, "GHOST");
    button(P_ARTIC, 2, 636, 396, 84, 26, "STACC");
    button(P_ARTIC, 3, 726, 396, 84, 26, "BTB");
    button(P_ARTIC, 4, 816, 396, 84, 26, "BTB OPEN");
    help(908, 396, 108, 26, "KEYSWITCHES");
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
  text(cr,
       "Samples: Karoryfer Black And Blue Basses (CC0) · Drogomir Smolken",
       24, kPanelHeight - 20, 7.0, 0, kDim.r, kDim.g, kDim.b);
  const char* status = "LIBRARY MISSING";
  Rgb statusColor = {0.95, 0.45, 0.35};
  if (state.libraryState == 1) {
    status = "LOADING…";
    statusColor = kAmber;
  } else if (state.libraryState == 2) {
    status = "READY";
    statusColor = kMint;
  }
  text(cr, status, 1016, kPanelHeight - 20, 7.0, 2, statusColor.r,
       statusColor.g, statusColor.b);
  const std::string version = std::string("v") + kVersion;
  text(cr, version, 1016, kPanelHeight - 32, 6.5, 2, kFaint.r, kFaint.g,
       kFaint.b);

  (void)shared;
}

void Panel::drawWidget(cairo_t* cr, const Widget& w, const Shared& shared,
                       const PanelState& state) const {
  const double v = w.kind == Kind::Help ? 0.0 : shared.get(w.param);
  switch (w.kind) {
    case Kind::Knob: {
      drawKnob(cr, w, v);
      const std::string val = valueText(w.param, shared);
      const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
      text(cr, val, w.x, w.y + w.r * 1.38 + 27, 7.5, 1, accent.r, accent.g,
           accent.b);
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
    case Kind::Help: {
      const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
      roundRect(cr, w.x, w.y, w.w, w.h, 4);
      cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0,
                                                         w.y + w.h);
      cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.18, 0.17, 0.16);
      cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.10, 0.10, 0.11);
      cairo_set_source(cr, pat);
      cairo_fill(cr);
      cairo_pattern_destroy(pat);
      setRgb(cr, accent, 0.55);
      cairo_set_line_width(cr, 1.0);
      roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 4);
      cairo_stroke(cr);
      text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.2, 7.6, 1,
           accent.r, accent.g, accent.b);
      break;
    }
  }
  (void)state;
}

void Panel::drawKnob(cairo_t* cr, const Widget& w, double value) const {
  const double cx = w.x;
  const double cy = w.y;
  const double r = w.r;
  const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
  const Rgb cap = accentProgram_ == 0 ? Rgb{0.84, 0.88, 0.92}
                                      : Rgb{0.91, 0.86, 0.77};

  // Fine tick ring, like the Suite Rack module knobs.
  setRgb(cr, accent, 0.42);
  cairo_set_line_width(cr, 1.0);
  for (int i = 0; i <= 10; ++i) {
    const double a = knobAngle(i / 10.0);
    cairo_move_to(cr, cx + std::cos(a) * r * 1.10,
                  cy + std::sin(a) * r * 1.10);
    cairo_line_to(cr, cx + std::cos(a) * r * 1.20,
                  cy + std::sin(a) * r * 1.20);
    cairo_stroke(cr);
  }

  // Dark outer body.
  cairo_pattern_t* body = cairo_pattern_create_linear(0, cy - r, 0, cy + r);
  cairo_pattern_add_color_stop_rgb(body, 0.0, 0.20, 0.21, 0.23);
  cairo_pattern_add_color_stop_rgb(body, 0.55, 0.11, 0.12, 0.14);
  cairo_pattern_add_color_stop_rgb(body, 1.0, 0.045, 0.050, 0.062);
  cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
  cairo_set_source(cr, body);
  cairo_fill(cr);
  cairo_pattern_destroy(body);
  setRgb(cr, {0, 0, 0}, 0.55);
  cairo_set_line_width(cr, 1.2);
  cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
  cairo_stroke(cr);

  // Light centre cap.
  cairo_pattern_t* face = cairo_pattern_create_linear(
      0, cy - r * 0.79, 0, cy + r * 0.79);
  cairo_pattern_add_color_stop_rgb(face, 0.0, cap.r, cap.g, cap.b);
  cairo_pattern_add_color_stop_rgb(face, 0.55, cap.r * 0.92, cap.g * 0.92,
                                   cap.b * 0.92);
  cairo_pattern_add_color_stop_rgb(face, 1.0, cap.r * 0.72, cap.g * 0.72,
                                   cap.b * 0.72);
  cairo_arc(cr, cx, cy, r * 0.79, 0, 2 * kPi);
  cairo_set_source(cr, face);
  cairo_fill(cr);
  cairo_pattern_destroy(face);
  setRgb(cr, {0, 0, 0}, 0.28);
  cairo_set_line_width(cr, 1.0);
  cairo_arc(cr, cx, cy, r * 0.79, 0, 2 * kPi);
  cairo_stroke(cr);

  const double a = knobAngle(std::min(std::max(value, 0.0), 1.0));

  // Accent value arc just outside the body.
  setRgb(cr, accent, 0.95);
  cairo_set_line_width(cr, 2.2);
  cairo_arc(cr, cx, cy, r + 1.8, knobAngle(0), a);
  cairo_stroke(cr);

  // Dark pointer across the cream cap.
  setRgb(cr, {0.07, 0.075, 0.085});
  cairo_set_line_width(cr, 2.4);
  cairo_move_to(cr, cx + std::cos(a) * r * 0.18,
                cy + std::sin(a) * r * 0.18);
  cairo_line_to(cr, cx + std::cos(a) * r * 0.62,
                cy + std::sin(a) * r * 0.62);
  cairo_stroke(cr);

  text(cr, w.label, cx, cy + r * 1.38 + 15, 8.5, 1, kText.r, kText.g,
       kText.b);
}

void Panel::drawButton(cairo_t* cr, const Widget& w, bool lit) const {
  const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
  const Rgb base = lit ? accent : Rgb{0.155, 0.145, 0.135};
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0, w.y + w.h);
  cairo_pattern_add_color_stop_rgb(pat, 0.0, base.r + 0.035, base.g + 0.030,
                                   base.b + 0.025);
  cairo_pattern_add_color_stop_rgb(pat, 1.0, base.r - 0.020, base.g - 0.020,
                                   base.b - 0.018);
  roundRect(cr, w.x, w.y, w.w, w.h, 4);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  if (lit) {
    setRgb(cr, {1.0, 0.95, 0.88}, 0.50);
  } else {
    setRgb(cr, {1.0, 0.95, 0.88}, 0.10);
  }
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 4);
  cairo_stroke(cr);
  text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.5, 8.2, 1,
       lit ? 0.070 : kText.r, lit ? 0.075 : kText.g, lit ? 0.070 : kText.b);
}

void Panel::drawPill(cairo_t* cr, const Widget& w, bool lit) const {
  const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
  const Rgb base = lit ? accent : Rgb{0.145, 0.135, 0.125};
  roundRect(cr, w.x, w.y, w.w, w.h, 4);
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0, w.y + w.h);
  cairo_pattern_add_color_stop_rgb(pat, 0.0, base.r + 0.030, base.g + 0.028,
                                   base.b + 0.024);
  cairo_pattern_add_color_stop_rgb(pat, 1.0, base.r - 0.018, base.g - 0.018,
                                   base.b - 0.016);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  setRgb(cr, {1.0, 0.95, 0.88}, lit ? 0.45 : 0.10);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 4);
  cairo_stroke(cr);
  text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.2, 7.6, 1,
       lit ? 0.070 : kText.r, lit ? 0.075 : kText.g, lit ? 0.070 : kText.b);
}

void Panel::drawTab(cairo_t* cr, const Widget& w, bool lit) const {
  const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
  const Rgb base = lit ? accent : Rgb{0.135, 0.130, 0.125};
  roundRect(cr, w.x, w.y, w.w, w.h, 4);
  cairo_pattern_t* pat = cairo_pattern_create_linear(0, w.y, 0, w.y + w.h);
  cairo_pattern_add_color_stop_rgb(pat, 0.0, base.r + 0.035, base.g + 0.032,
                                   base.b + 0.028);
  cairo_pattern_add_color_stop_rgb(pat, 1.0, base.r - 0.020, base.g - 0.020,
                                   base.b - 0.018);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  setRgb(cr, {1.0, 0.95, 0.88}, lit ? 0.50 : 0.10);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, w.x + 0.5, w.y + 0.5, w.w - 1, w.h - 1, 4);
  cairo_stroke(cr);
  text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.6, 8.6, 1,
       lit ? 0.070 : kText.r, lit ? 0.075 : kText.g, lit ? 0.070 : kText.b);
}

bool Panel::hitWidget(const Widget& w, double x, double y) const {
  if (w.kind == Kind::Knob) {
    const double dx = x - w.x;
    const double dy = y - w.y;
    return dx * dx + dy * dy <= w.r * w.r * 1.7;
  }
  return x >= w.x && x <= w.x + w.w && y >= w.y && y <= w.y + w.h;
}

bool Panel::hitFretboard(const PanelState& state, double x, double y,
                         int* note) const {
  if (x < 0.0 || x > kPanelWidth || y < 56.0 || y > 360.0) {
    return false;
  }
  const PhotoView view = photoView(state.program);
  const PhotoCal& cal = photoCal(state.program);
  const double ca = std::cos(view.angle);
  const double sa = std::sin(view.angle);
  const double dx = x - view.tx;
  const double dy = y - view.ty;
  const double ix = view.nutX + (ca * dx + sa * dy) / view.scale;
  const double iy = view.nutY + (-sa * dx + ca * dy) / view.scale;

  // Include the open-string dots, which sit just behind the nut.
  if (ix < cal.bodyX - 6.0 || ix > cal.nutX + 55.0) {
    return false;
  }
  int fret = 0;
  // The open-string dots sit on the nut, so give the nut wire a small open
  // zone. Fret 1 starts just inside it.
  if (ix < cal.nutX - 6.0) {
    for (int f = 1; f <= cal.frets; ++f) {
      if (ix > cal.wire[f]) {
        fret = f;
        break;
      }
    }
    if (fret == 0) {
      fret = cal.frets;
    }
  }
  const double t =
      (ix - cal.strNutX) / (cal.strBodyX - cal.strNutX);

  int bestString = -1;
  double bestDist = 1.0e9;
  double nearestSpacing = 12.0;
  for (int s = 0; s < 5; ++s) {
    const double sy = cal.nutY[s] + (cal.bodyY[s] - cal.nutY[s]) * t;
    const double d = std::fabs(iy - sy);
    if (d < bestDist) {
      bestDist = d;
      bestString = s;
    }
  }
  for (int s = 0; s < 4; ++s) {
    const double y0 = cal.nutY[s] + (cal.bodyY[s] - cal.nutY[s]) * t;
    const double y1 =
        cal.nutY[s + 1] + (cal.bodyY[s + 1] - cal.nutY[s + 1]) * t;
    nearestSpacing = std::min(nearestSpacing, std::fabs(y1 - y0));
  }
  if (bestString < 0 || bestDist > std::max(7.0, nearestSpacing * 0.9)) {
    return false;
  }

  constexpr int kOpen[5] = {23, 28, 33, 38, 43};
  const int value = kOpen[bestString] + fret;
  if (value < 16 || value > 64) {
    return false;
  }
  *note = value;
  return true;
}

bool Panel::pointerDown(Shared& shared, PanelState& state, double x, double y,
                        bool fine) {
  (void)fine;
  mouseX_ = x;
  mouseY_ = y;
  layout(state);
  if (state.keyswitchHelp) {
    if (inRect(x, y, kKsCloseX, kKsCloseY, kKsCloseW, kKsCloseH) ||
        !inRect(x, y, kKsCardX, kKsCardY, kKsCardW, kKsCardH)) {
      state.keyswitchHelp = false;
    }
    // The help card is modal: consume every click.
    return true;
  }
  if (state.presetOpen) {
    if (inRect(x, y, kPresetCloseX, kPresetCloseY, kPresetCloseW,
               kPresetCloseH) ||
        !inRect(x, y, kPresetCardX, kPresetCardY, kPresetCardW,
                kPresetCardH)) {
      state.presetOpen = false;
      return true;
    }
    for (int i = 0; i < kPresetCount; ++i) {
      const RowRect r = presetRowRect(i);
      if (inRect(x, y, r.x, r.y, r.w, r.h)) {
        applyPreset(shared, state, i);
        return true;
      }
    }
    return true;
  }
  if (inRect(x, y, kPresetPrevX, kPresetPrevY, kPresetPrevW,
             kPresetPrevH) ||
      inRect(x, y, kPresetNextX, kPresetNextY, kPresetNextW,
             kPresetNextH)) {
    const bool prev = x < 480.0;
    int idx = state.preset;
    if (idx < 0 || idx >= kPresetCount) {
      idx = prev ? kPresetCount - 1 : 0;
    } else {
      idx = (idx + (prev ? kPresetCount - 1 : 1)) % kPresetCount;
    }
    applyPreset(shared, state, idx);
    return true;
  }
  if (inRect(x, y, kPresetNameX, kPresetNameY, kPresetNameW,
             kPresetNameH) ||
      inRect(x, y, kPresetBrowseX, kPresetBrowseY, kPresetBrowseW,
             kPresetBrowseH)) {
    state.presetOpen = true;
    state.keyswitchHelp = false;
    return true;
  }
  if (inRect(x, y, kLegatoX, kLegatoY, kLegatoW, kLegatoH)) {
    const int mode = (std::clamp(state.legato, 0, 3) + 1) % 4;
    shared.set(P_LEGATO, mode);
    state.legato = mode;
    return true;
  }
  if (inRect(x, y, kAltPickX, kAltPickY, kAltPickW, kAltPickH)) {
    const int mode = (std::clamp(state.altPick, 0, 3) + 1) % 4;
    shared.set(P_ALT_PICK, mode);
    state.altPick = mode;
    return true;
  }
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
      state.presetEdited = true;
      if (twice) {
        shared.set(w.param, kParamSpecs[w.param].def);
        return true;
      }
      dragParam_ = static_cast<int>(w.param);
      dragStartY_ = y;
      dragStartValue_ = shared.get(w.param);
      return false;
    }
    if (w.kind == Kind::Help) {
      state.keyswitchHelp = true;
      state.presetOpen = false;
      return true;
    } else if (w.kind == Kind::Tab) {
      shared.set(w.param, static_cast<double>(w.value));
      if (w.param == P_PROGRAM) {
        state.preset = -1;
        state.presetEdited = false;
      } else {
        state.presetEdited = true;
      }
    } else if (w.kind == Kind::Button) {
      shared.set(w.param, static_cast<double>(w.value));
      state.presetEdited = true;
    } else {
      shared.set(w.param, shared.get(w.param) > 0.5 ? 0.0 : 1.0);
      state.presetEdited = true;
    }
    return true;
  }
  int note = -1;
  if (onAudition && hitFretboard(state, x, y, &note)) {
    auditionActive_ = true;
    auditionNote_ = note;
    onAudition(note, true);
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
    if (auditionActive_) {
      int note = -1;
      if (hitFretboard(state, x, y, &note) && note != auditionNote_) {
        onAudition(auditionNote_, false);
        auditionNote_ = note;
        onAudition(note, true);
      }
    }
    return false;
  }
  const double range = fine ? 900.0 : 180.0;
  double v = dragStartValue_ + (dragStartY_ - y) / range;
  v = std::min(1.0, std::max(0.0, v));
  shared.set(static_cast<uint32_t>(dragParam_), v);
  return true;
}

bool Panel::pointerScroll(Shared& shared, PanelState& state, double x,
                         double y, double delta, bool fine) {
  if (delta == 0.0) {
    return false;
  }
  layout(state);
  for (const Widget& w : widgets_) {
    if (w.kind != Kind::Knob || !hitWidget(w, x, y)) {
      continue;
    }
    const ParamSpec& s = kParamSpecs[w.param];
    const double span = s.max - s.min;
    const double step = s.stepped ? 1.0 : span * (fine ? 0.002 : 0.02);
    double v = shared.get(w.param) + delta * step;
    v = std::clamp(v, s.min, s.max);
    if (s.stepped) {
      v = std::round(v);
    }
    shared.set(w.param, v);
    state.presetEdited = true;
    return true;
  }
  return false;
}

void Panel::pointerUp() {
  dragParam_ = -1;
  if (auditionActive_) {
    onAudition(auditionNote_, false);
    auditionActive_ = false;
    auditionNote_ = -1;
  }
}

void Panel::drawKeyswitchHelp(cairo_t* cr, const PanelState& state) const {
  const Rgb accent = state.program == 0 ? kBlueHot : kAmber;

  // Dim the panel behind the modal card.
  cairo_set_source_rgba(cr, 0.008, 0.010, 0.016, 0.72);
  cairo_rectangle(cr, 0, 0, kPanelWidth, kPanelHeight);
  cairo_fill(cr);

  setRgb(cr, {0, 0, 0}, 0.55);
  roundRect(cr, kKsCardX + 4, kKsCardY + 6, kKsCardW, kKsCardH, 8);
  cairo_fill(cr);

  roundRect(cr, kKsCardX, kKsCardY, kKsCardW, kKsCardH, 8);
  setRgb(cr, {0.052, 0.058, 0.072}, 1.0);
  cairo_fill(cr);
  setRgb(cr, accent, 0.38);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, kKsCardX + 0.5, kKsCardY + 0.5, kKsCardW - 1,
            kKsCardH - 1, 8);
  cairo_stroke(cr);

  setRgb(cr, accent, 0.90);
  cairo_rectangle(cr, kKsCardX + 1, kKsCardY + 1, kKsCardW - 2, 3);
  cairo_fill(cr);

  text(cr, "KEYSWITCHES", kKsCardX + 30, kKsCardY + 38, 17.0, 0, kText.r,
       kText.g, kText.b);
  text(cr, state.program == 0 ? "BLACK BASS ONLY · HOST MIDI NOTES 12-16"
                              : "BLACK BASS · HOST MIDI NOTES 12-16",
       kKsCardX + 30, kKsCardY + 58, 8.0, 0, kDim.r, kDim.g, kDim.b);

  setRgb(cr, {1, 1, 1}, 0.10);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, kKsCardX + 30, kKsCardY + 72.5);
  cairo_line_to(cr, kKsCardX + kKsCardW - 30, kKsCardY + 72.5);
  cairo_stroke(cr);

  for (int i = 0; i < suite::kKeyswitchCount; ++i) {
    const double y = kKsCardY + 98 + i * 32;
    const bool active = i == state.artic;
    if (active) {
      roundRect(cr, kKsCardX + 24, y - 6, kKsCardW - 48, 28, 4);
      setRgb(cr, accent, 0.14);
      cairo_fill(cr);
      setRgb(cr, accent, 0.40);
      cairo_set_line_width(cr, 1.0);
      roundRect(cr, kKsCardX + 24.5, y - 5.5, kKsCardW - 49, 27, 4);
      cairo_stroke(cr);
    }
    char number[8];
    std::snprintf(number, sizeof(number), "%d", suite::kKeyswitches[i].note);
    setRgb(cr, accent, active ? 1.0 : 0.72);
    text(cr, number, kKsCardX + 40, y + 12, 10.5, 0, accent.r, accent.g,
         accent.b);
    text(cr, suite::kKeyswitches[i].name, kKsCardX + 104, y + 12, 10.5, 0,
         active ? accent.r : kText.r, active ? accent.g : kText.g,
         active ? accent.b : kText.b);
  }

  const char* lines[] = {
      "Send these notes from your MIDI editor to switch articulation.",
      "CLAP hosts display them as named keys in the piano roll.",
      "The on-screen buttons and the artic parameter follow incoming",
      "keyswitches. Keyswitch notes are silent and never play as notes.",
      "The blue bass has no articulations; switch to BLACK to use them.",
  };
  for (int i = 0; i < 5; ++i) {
    const bool last = i == 4;
    const Rgb c = last ? kText : kDim;
    text(cr, lines[i], kKsCardX + 30, kKsCardY + 274 + i * 15.5, 8.0, 0,
         c.r, c.g, c.b);
  }
  text(cr,
       "LEGATO: 8 Off · 9 Slide · 10 Hammer/Pull · 11 Auto · "
       "12 Pluck/Normal + Legato Off",
       kKsCardX + 30, kKsCardY + 356, 7.2, 0, accent.r, accent.g, accent.b);

  roundRect(cr, kKsCloseX, kKsCloseY, kKsCloseW, kKsCloseH, 4);
  setRgb(cr, accent, 0.95);
  cairo_fill(cr);
  setRgb(cr, {1.0, 0.96, 0.90}, 0.45);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, kKsCloseX + 0.5, kKsCloseY + 0.5, kKsCloseW - 1,
            kKsCloseH - 1, 4);
  cairo_stroke(cr);
  text(cr, "CLOSE", kKsCloseX + kKsCloseW * 0.5, kKsCloseY + 17.5, 8.4, 1,
       0.07, 0.075, 0.07);
}

void Panel::drawPresetBrowser(cairo_t* cr, const PanelState& state) const {
  const Rgb accent = state.program == 0 ? kBlueHot : kAmber;

  cairo_set_source_rgba(cr, 0.008, 0.010, 0.016, 0.74);
  cairo_rectangle(cr, 0, 0, kPanelWidth, kPanelHeight);
  cairo_fill(cr);

  setRgb(cr, {0, 0, 0}, 0.55);
  roundRect(cr, kPresetCardX + 4, kPresetCardY + 6, kPresetCardW,
            kPresetCardH, 8);
  cairo_fill(cr);

  roundRect(cr, kPresetCardX, kPresetCardY, kPresetCardW, kPresetCardH, 8);
  setRgb(cr, {0.041, 0.046, 0.056}, 1.0);
  cairo_fill(cr);
  setRgb(cr, accent, 0.38);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, kPresetCardX + 0.5, kPresetCardY + 0.5, kPresetCardW - 1,
            kPresetCardH - 1, 8);
  cairo_stroke(cr);

  setRgb(cr, accent, 0.90);
  cairo_rectangle(cr, kPresetCardX + 1, kPresetCardY + 1, kPresetCardW - 2, 3);
  cairo_fill(cr);

  text(cr, "PRESETS", kPresetCardX + 30, kPresetCardY + 40, 17.0, 0, kText.r,
       kText.g, kText.b);
  text(cr, "FACTORY STATES · 3 PER BASS", kPresetCardX + 30,
       kPresetCardY + 60, 8.0, 0, kDim.r, kDim.g, kDim.b);
  setRgb(cr, {1, 1, 1}, 0.10);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, kPresetCardX + 30, kPresetCardY + 74.5);
  cairo_line_to(cr, kPresetCardX + kPresetCardW - 30, kPresetCardY + 74.5);
  cairo_stroke(cr);

  text(cr, "BLUE BASS", 210, 174, 9.0, 0, kBlueHot.r, kBlueHot.g,
       kBlueHot.b);
  text(cr, "BLACK BASS", 550, 174, 9.0, 0, kAmber.r, kAmber.g, kAmber.b);

  for (int i = 0; i < kPresetCount; ++i) {
    const RowRect r = presetRowRect(i);
    const bool active = i == state.preset;
    const Rgb rowAccent = i < 3 ? kBlueHot : kAmber;
    roundRect(cr, r.x, r.y, r.w, r.h, 4);
    if (active) {
      setRgb(cr, rowAccent, 0.14);
    } else {
      setRgb(cr, {0.060, 0.065, 0.076}, 1.0);
    }
    cairo_fill(cr);
    setRgb(cr, active ? rowAccent : Rgb{1, 1, 1}, active ? 0.55 : 0.08);
    cairo_set_line_width(cr, 1.0);
    roundRect(cr, r.x + 0.5, r.y + 0.5, r.w - 1, r.h - 1, 4);
    cairo_stroke(cr);
    text(cr, kPresets[i].name, r.x + 14, r.y + 22, 10.0, 0,
         active ? rowAccent.r : kText.r, active ? rowAccent.g : kText.g,
         active ? rowAccent.b : kText.b);
    text(cr, kPresets[i].description, r.x + 14, r.y + 39, 7.0, 0, kDim.r,
         kDim.g, kDim.b);
  }

  text(cr, "First two per bass are mono · the third is a wider colour.",
       kPresetCardX + 30, kPresetCardY + 356, 7.2, 0, kDim.r, kDim.g, kDim.b);

  roundRect(cr, kPresetCloseX, kPresetCloseY, kPresetCloseW, kPresetCloseH,
            4);
  setRgb(cr, accent, 0.95);
  cairo_fill(cr);
  setRgb(cr, {1.0, 0.96, 0.90}, 0.45);
  cairo_set_line_width(cr, 1.0);
  roundRect(cr, kPresetCloseX + 0.5, kPresetCloseY + 0.5, kPresetCloseW - 1,
            kPresetCloseH - 1, 4);
  cairo_stroke(cr);
  text(cr, "CLOSE", kPresetCloseX + kPresetCloseW * 0.5,
       kPresetCloseY + 17.5, 8.4, 1, 0.07, 0.075, 0.07);
}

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
  const Rgb accent = accentProgram_ == 0 ? kBlueHot : kAmber;
  setRgb(cr, accent, 0.55);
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
