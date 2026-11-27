// Suite Bass — panel.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cairo.h>

#include <string>
#include <vector>

#include "params.hpp"

namespace suite {

constexpr int kPanelWidth = 1040;
constexpr int kPanelHeight = 640;

struct PanelState {
  int program = 0;
  bool warm = false;
  int artic = 0;
  bool mono = false;
  bool lowStr = false;

  uint32_t seen[128] = {};
  float hit[128] = {};
  float hitVel[128] = {};
  bool active[128] = {};
  int lastNote = -1;
  float lastNoteLife = 0.0f;

  int libraryState = 0;
  int loadedProgram = -1;
  float outPeak = 0.0f;
};

class Panel {
public:
  Panel();
  ~Panel();

  Panel(const Panel&) = delete;
  Panel& operator=(const Panel&) = delete;

  void loadFont(const std::string& dir);
  void loadImages(const std::string& dir);
  void tick(const Shared& shared, PanelState& state);
  void draw(cairo_t* cr, const Shared& shared, const PanelState& state);

  bool pointerDown(Shared& shared, PanelState& state, double x, double y,
                   bool fine);
  bool pointerMove(Shared& shared, PanelState& state, double x, double y,
                   bool fine);
  void pointerUp();
  bool dragging() const { return dragParam_ >= 0; }

  struct Rect {
    double x, y, w, h;
  };
  std::vector<Rect> widgetRects() const;

private:
  enum class Kind { Knob, Button, Pill, Tab };

  struct Widget {
    Kind kind = Kind::Knob;
    uint32_t param = 0;
    uint32_t value = 0;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0, r = 0.0;
    std::string label;
  };

  void layout(const PanelState& state);
  void drawHeader(cairo_t* cr, const Shared& shared, const PanelState& state) const;
  void drawStage(cairo_t* cr, const PanelState& state) const;
  void drawBass(cairo_t* cr, const PanelState& state) const;
  void drawFretboard(cairo_t* cr, const PanelState& state) const;
  void drawPhotoStage(cairo_t* cr, const PanelState& state) const;
  void drawPhotoDots(cairo_t* cr, const PanelState& state, double ox, double oy,
                     double scale) const;
  void drawControls(cairo_t* cr, const Shared& shared, const PanelState& state) const;
  void drawWidget(cairo_t* cr, const Widget& w, const Shared& shared,
                  const PanelState& state) const;
  void drawKnob(cairo_t* cr, const Widget& w, double value) const;
  void drawButton(cairo_t* cr, const Widget& w, bool lit) const;
  void drawPill(cairo_t* cr, const Widget& w, bool lit) const;
  void drawTab(cairo_t* cr, const Widget& w, bool lit) const;
  void drawValueBubble(cairo_t* cr, uint32_t param, double value) const;
  bool hitWidget(const Widget& w, double x, double y) const;

  void text(cairo_t* cr, const char* s, double x, double y, double size,
            int align, double r, double g, double b) const;
  void text(cairo_t* cr, const std::string& s, double x, double y, double size,
            int align, double r, double g, double b) const;

  std::string valueText(uint32_t param, const Shared& shared) const;
  static std::string noteName(int key);
  static bool noteToFret(int key, int program, int* string, int* fret);

  std::vector<Widget> widgets_;
  int dragParam_ = -1;
  double dragStartY_ = 0.0;
  double dragStartValue_ = 0.0;
  double mouseX_ = 0.0;
  double mouseY_ = 0.0;
  uint32_t lastClickParam_ = 0xffffffffu;
  double lastClickTime_ = -1.0;

  cairo_surface_t* grain_ = nullptr;
  void* ft_ = nullptr;
  void* ftFace_ = nullptr;
  cairo_font_face_t* font_ = nullptr;
  cairo_surface_t* bluePhoto_ = nullptr;
  cairo_surface_t* blackPhoto_ = nullptr;
  cairo_surface_t* blueShadow_ = nullptr;
  cairo_surface_t* blackShadow_ = nullptr;
  cairo_surface_t* blueRim_ = nullptr;
  cairo_surface_t* blackRim_ = nullptr;
};

} // namespace suite
