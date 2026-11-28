// Suite Bass — LV2 UI (X11 + Cairo)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The host owns the widget size.  On every allocation we letterbox the
// 1040x640 panel into whatever we are given and redraw.  We never call
// XResizeWindow or the host's ui_resize in response to a configure event:
// suil turns those into another GTK allocation, which arrives back as another
// configure event, and the window flickers and eventually wedges Ardour.
//
// Redraws are throttled to ~30 Hz from the idle interface.  Hosts call idle
// from a GTK idle handler, which can run thousands of times a second; drawing
// every call starves the host's main loop.

#include <lv2/core/lv2.h>
#include <lv2/ui/ui.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo-xlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>

#include "params.hpp"
#include "ui/geometry.hpp"
#include "ui/panel.hpp"

namespace {

constexpr const char* kUiUri =
    "https://github.com/tylorismusic-commits/suite-bass-instrument#ui";
constexpr uint32_t kFirstParam = 3;
constexpr uint32_t kUiNotePort = kFirstParam + suite::P_COUNT + 9;
constexpr uint32_t kUiGatePort = kFirstParam + suite::P_COUNT + 10;
constexpr uint32_t kUiArticPort = kFirstParam + suite::P_COUNT + 11;
constexpr uint32_t kUiLegatoPort = kFirstParam + suite::P_COUNT + 12;
constexpr auto kFrameInterval = std::chrono::milliseconds(33);

struct Ui {
  LV2UI_Write_Function write = nullptr;
  LV2UI_Controller controller = nullptr;
  const LV2UI_Resize* hostResize = nullptr;

  suite::Shared shared;
  suite::Panel panel;
  suite::PanelState state;

  Display* dpy = nullptr;
  Window win = 0;
  cairo_surface_t* windowSurface = nullptr;
  cairo_surface_t* backing = nullptr;
  cairo_t* cr = nullptr;
  cairo_format_t format = CAIRO_FORMAT_RGB24;

  uint32_t width = suite::kPanelWidth;
  uint32_t height = suite::kPanelHeight;

  bool dirty = true;
  int lastNote = 35;
  int lastVelocity = 100;
  float lastTrigger = 0.0f;
  std::chrono::steady_clock::time_point lastFrame{};

  // Largest uniform scale that fits the panel into the host allocation.
  double layoutScale() const {
    const double sx = static_cast<double>(width) / suite::kPanelWidth;
    const double sy = static_cast<double>(height) / suite::kPanelHeight;
    return std::min(sx, sy);
  }

  double offsetX() const {
    return (static_cast<double>(width) - suite::kPanelWidth * layoutScale()) * 0.5;
  }

  double offsetY() const {
    return (static_cast<double>(height) - suite::kPanelHeight * layoutScale()) * 0.5;
  }

  void rebuildSurfaces() {
    if (cr) {
      cairo_destroy(cr);
      cr = nullptr;
    }
    if (backing) {
      cairo_surface_destroy(backing);
      backing = nullptr;
    }
    backing = cairo_image_surface_create(format, static_cast<int>(width),
                                         static_cast<int>(height));
    cr = cairo_create(backing);
    if (windowSurface) {
      cairo_xlib_surface_set_size(windowSurface, width, height);
    }
  }

  // Adopt the size the host gave us.  No XResizeWindow: suil already sized the
  // window, and a resize from here would re-enter the allocation loop.
  void configure(uint32_t w, uint32_t h) {
    if (w == 0 || h == 0 || (w == width && h == height)) {
      return;
    }
    width = w;
    height = h;
    rebuildSurfaces();
    dirty = true;
  }

  void handleEvent(const XEvent& ev) {
    const double s = layoutScale();
    const double ox = offsetX();
    const double oy = offsetY();
    auto toLogicalX = [&](int x) { return (x - ox) / s; };
    auto toLogicalY = [&](int y) { return (y - oy) / s; };

    switch (ev.type) {
      case ConfigureNotify:
        configure(static_cast<uint32_t>(ev.xconfigure.width),
                  static_cast<uint32_t>(ev.xconfigure.height));
        break;
      case Expose:
        if (ev.xexpose.count == 0) {
          draw();
        }
        break;
      case ButtonPress: {
        // X only delivers KeyPress to the focused window. Take focus so the
        // typed-value field receives keys after a right-click.
        if (dpy && win) {
          XSetInputFocus(dpy, win, RevertToParent, CurrentTime);
          XFlush(dpy);
        }
        const bool fine = (ev.xbutton.state & ShiftMask) != 0;
        if (ev.xbutton.button == Button1) {
          panel.pointerDown(shared, state, toLogicalX(ev.xbutton.x),
                            toLogicalY(ev.xbutton.y), fine);
        } else if (ev.xbutton.button == Button4 ||
                   ev.xbutton.button == Button5) {
          panel.pointerScroll(shared, state, toLogicalX(ev.xbutton.x),
                              toLogicalY(ev.xbutton.y),
                              ev.xbutton.button == Button4 ? 1.0 : -1.0,
                              fine);
        }
        dirty = true;
        break;
      }
      case ButtonRelease:
        panel.pointerUp();
        dirty = true;
        break;
      case MotionNotify: {
        const bool fine = (ev.xmotion.state & ShiftMask) != 0;
        panel.pointerMove(shared, state, toLogicalX(ev.xmotion.x),
                          toLogicalY(ev.xmotion.y), fine);
        dirty = true;
        break;
      }
      default:
        break;
    }
  }

  void draw() {
    if (!cr || !windowSurface || width < 8 || height < 8) {
      return;
    }

    // Push changed controls to the host.
    for (uint32_t i = 0; i < suite::P_COUNT; ++i) {
      if (!shared.takeDirty(i)) {
        continue;
      }
      const float v = static_cast<float>(shared.get(i));
      if (write) {
        write(controller, kFirstParam + i, sizeof(float), 0, &v);
      }
    }

    // Letterbox: dark surround, panel centred and uniformly scaled.
    cairo_save(cr);
    cairo_set_source_rgb(cr, 0.043, 0.047, 0.051);
    cairo_paint(cr);
    cairo_translate(cr, offsetX(), offsetY());
    cairo_scale(cr, layoutScale(), layoutScale());
    cairo_rectangle(cr, 0, 0, suite::kPanelWidth, suite::kPanelHeight);
    cairo_clip(cr);
    panel.tick(shared, state);
    panel.draw(cr, shared, state);
    cairo_restore(cr);
    cairo_surface_flush(backing);

    cairo_t* xcr = cairo_create(windowSurface);
    cairo_set_source_surface(xcr, backing, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(xcr), CAIRO_FILTER_NEAREST);
    cairo_paint(xcr);
    cairo_destroy(xcr);
    // Required: cairo buffers the composite for Xlib surfaces.
    cairo_surface_flush(windowSurface);
    XFlush(dpy);
  }

  int idle() {
    while (dpy && XPending(dpy) > 0) {
      XEvent ev;
      XNextEvent(dpy, &ev);
      handleEvent(ev);
    }
    const auto now = std::chrono::steady_clock::now();
    if (dirty || now - lastFrame >= kFrameInterval) {
      draw();
      dirty = false;
      lastFrame = now;
    }
    return 0;
  }
};

LV2UI_Handle uiInstantiate(const LV2UI_Descriptor*, const char* /*pluginUri*/,
                           const char* bundlePath, LV2UI_Write_Function write,
                           LV2UI_Controller controller, LV2UI_Widget* widget,
                           const LV2_Feature* const* features) {
  void* parent = nullptr;
  const LV2UI_Resize* hostResize = nullptr;
  const float* scaleHint = nullptr;
  for (const LV2_Feature* const* f = features; f && *f; ++f) {
    if (!std::strcmp((*f)->URI, LV2_UI__parent)) {
      parent = (*f)->data;
    } else if (!std::strcmp((*f)->URI, LV2_UI__resize)) {
      hostResize = static_cast<const LV2UI_Resize*>(f[0]->data);
    } else if (!std::strcmp((*f)->URI, LV2_UI__scaleFactor)) {
      scaleHint = static_cast<const float*>(f[0]->data);
    }
  }

  auto* ui = new Ui();
  ui->write = write;
  ui->panel.onAudition = [ui](int note, bool on) {
    if (!ui->write) {
      return;
    }
    const float n = static_cast<float>(note);
    const float g = on ? 1.0f : 0.0f;
    ui->write(ui->controller, kUiNotePort, sizeof(float), 0, &n);
    ui->write(ui->controller, kUiGatePort, sizeof(float), 0, &g);
  };
  ui->controller = controller;
  ui->hostResize = hostResize;

  ui->dpy = XOpenDisplay(nullptr);
  if (!ui->dpy) {
    delete ui;
    return nullptr;
  }

  const int screen = DefaultScreen(ui->dpy);
  const int screenH = DisplayHeight(ui->dpy, screen);
  const double fitScale = suite::clampScale(std::min(
      1.0, std::max(suite::kMinUiScale,
                    (screenH - 120.0) / suite::kPanelHeight)));
  const double requested =
      scaleHint && *scaleHint > 0.0f ? suite::clampScale(*scaleHint) : 1.0;
  const double initialScale = std::min(requested, fitScale);
  const suite::UiSize initial = suite::sizeForScale(initialScale);
  ui->width = initial.width;
  ui->height = initial.height;

  const Window parentWindow =
      parent ? static_cast<Window>(reinterpret_cast<uintptr_t>(parent))
             : RootWindow(ui->dpy, screen);

  XSetWindowAttributes attrs{};
  attrs.background_pixel = BlackPixel(ui->dpy, screen);
  attrs.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                     PointerMotionMask | Button1MotionMask | ButtonMotionMask |
                     KeyPressMask | StructureNotifyMask;
  ui->win = XCreateWindow(ui->dpy, parentWindow, 0, 0, ui->width, ui->height, 0,
                          CopyFromParent, InputOutput, CopyFromParent,
                          CWBackPixel | CWEventMask, &attrs);
  XStoreName(ui->dpy, ui->win, "Suite Bass");
  XMapRaised(ui->dpy, ui->win);

  // suil derives the host widget's minimum and maximum size from the X11
  // size hints.  Without PMinSize the minimum becomes the current window size,
  // so the plugin window could only ever grow.
  {
    const suite::UiSize minSize = suite::sizeForScale(suite::kMinUiScale);
    const suite::UiSize maxSize = suite::sizeForScale(suite::kMaxUiScale);
    XSizeHints hints{};
    hints.flags = PMinSize | PMaxSize | PBaseSize | PWinGravity;
    hints.min_width = static_cast<int>(minSize.width);
    hints.min_height = static_cast<int>(minSize.height);
    hints.max_width = static_cast<int>(maxSize.width);
    hints.max_height = static_cast<int>(maxSize.height);
    hints.base_width = suite::kPanelWidth;
    hints.base_height = suite::kPanelHeight;
    hints.win_gravity = NorthWestGravity;
    XSetWMNormalHints(ui->dpy, ui->win, &hints);
  }

  ui->format = DefaultDepth(ui->dpy, screen) == 32 ? CAIRO_FORMAT_ARGB32
                                                   : CAIRO_FORMAT_RGB24;
  ui->windowSurface = cairo_xlib_surface_create(
      ui->dpy, ui->win, DefaultVisual(ui->dpy, screen), ui->width, ui->height);
  ui->rebuildSurfaces();
  XFlush(ui->dpy);

  std::string dir = bundlePath ? bundlePath : "";
  ui->panel.loadFont(dir);
  ui->panel.loadImages(dir);

  // Ask for the logical size once, so a host that sizes the window from the
  // widget's preferred size opens us at 1040x640.  After this the host owns
  // the size and we only follow allocations.
  if (ui->hostResize && ui->hostResize->ui_resize) {
    ui->hostResize->ui_resize(ui->hostResize->handle,
                              static_cast<int>(ui->width),
                              static_cast<int>(ui->height));
  }

  *widget = reinterpret_cast<LV2UI_Widget>(static_cast<uintptr_t>(ui->win));
  return ui;
}

void uiCleanup(LV2UI_Handle handle) {
  auto* ui = static_cast<Ui*>(handle);
  if (ui->cr) {
    cairo_destroy(ui->cr);
  }
  if (ui->backing) {
    cairo_surface_destroy(ui->backing);
  }
  if (ui->windowSurface) {
    cairo_surface_destroy(ui->windowSurface);
  }
  if (ui->dpy) {
    XDestroyWindow(ui->dpy, ui->win);
    XCloseDisplay(ui->dpy);
  }
  delete ui;
}

void uiPortEvent(LV2UI_Handle handle, uint32_t port, uint32_t size,
                 uint32_t format, const void* buffer) {
  auto* ui = static_cast<Ui*>(handle);
  if (format != 0 || size != sizeof(float) || !buffer) {
    return;
  }
  const float v = *static_cast<const float*>(buffer);
  if (port >= kFirstParam && port < kFirstParam + suite::P_COUNT) {
    ui->shared.setFromHost(port - kFirstParam, static_cast<double>(v));
    ui->dirty = true;
    return;
  }
  // Meter and status ports follow the parameter block directly.
  constexpr uint32_t kMeterBase = kFirstParam + suite::P_COUNT;
  switch (port) {
    case kMeterBase + 2:
      ui->shared.libraryState.store(static_cast<int>(v + 0.5f));
      ui->dirty = true;
      break;
    case kMeterBase + 3:
      ui->shared.loadedProgram.store(static_cast<int>(v + 0.5f));
      ui->dirty = true;
      break;
    case kMeterBase + 4:
      ui->lastNote = static_cast<int>(v + 0.5f);
      break;
    case kMeterBase + 5:
      ui->lastVelocity = static_cast<int>(v * 127.0f + 0.5f);
      break;
    case kMeterBase + 6:
      if (v != ui->lastTrigger) {
        ui->lastTrigger = v;
        ui->shared.noteOnUi(ui->lastNote, ui->lastVelocity);
      }
      break;
    case kMeterBase + 7:
      if (v < 0.5f && ui->lastNote >= 0) {
        ui->shared.noteOffUi(ui->lastNote);
      }
      break;
    case kMeterBase + 8:
      ui->shared.outPeak.store(v);
      break;
    case kUiArticPort:
      ui->shared.setFromHost(suite::P_ARTIC, static_cast<double>(v));
      ui->dirty = true;
      break;
    case kUiLegatoPort:
      ui->shared.setFromHost(suite::P_LEGATO, static_cast<double>(v));
      ui->dirty = true;
      break;
    default:
      break;
  }
}

int uiIdle(LV2UI_Handle handle) {
  return static_cast<Ui*>(handle)->idle();
}

const LV2UI_Idle_Interface kIdleInterface = {uiIdle};

const void* uiExtensionData(const char* uri) {
  if (uri && !std::strcmp(uri, LV2_UI__idleInterface)) {
    return &kIdleInterface;
  }
  return nullptr;
}

const LV2UI_Descriptor kUiDescriptor = {kUiUri, uiInstantiate, uiCleanup,
                                        uiPortEvent, uiExtensionData};

} // namespace

LV2_SYMBOL_EXPORT const LV2UI_Descriptor* lv2ui_descriptor(uint32_t index) {
  return index == 0 ? &kUiDescriptor : nullptr;
}
