// Suite Bass — CLAP instrument
// SPDX-License-Identifier: GPL-3.0-or-later

#include <clap/all.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cairo-xlib.h>
#include <dlfcn.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "engine.hpp"
#include "keyswitch.hpp"
#include "params.hpp"
#include "ui/geometry.hpp"
#include "ui/panel.hpp"
#include "version.hpp"

namespace suite {
namespace {

// ---------------------------------------------------------------------------
// X11 editor
// ---------------------------------------------------------------------------

std::string bundleResourceDir() {
  Dl_info info{};
  if (dladdr(reinterpret_cast<void*>(&bundleResourceDir), &info) &&
      info.dli_fname) {
    std::string path = info.dli_fname;
    const size_t slash = path.rfind('/');
    if (slash != std::string::npos) {
      path = path.substr(0, slash);
    }
    return path + "/SuiteBass.resources";
  }
  return "SuiteBass.resources";
}

double fitScaleForScreen() {
  Display* dpy = XOpenDisplay(nullptr);
  if (!dpy) {
    return 1.0;
  }
  const int screen = DefaultScreen(dpy);
  const int screenH = DisplayHeight(dpy, screen);
  XCloseDisplay(dpy);
  const double fit = (screenH - 120.0) / static_cast<double>(kPanelHeight);
  return clampScale(std::min(1.0, std::max(kMinUiScale, fit)));
}

class Editor {
public:
  Editor(Shared& shared, Engine& engine) : shared_(shared), engine_(engine) {
    panel_.onAudition = [this](int note, bool on) {
      if (on) {
        engine_.noteOn(note, 110);
      } else {
        engine_.noteOff(note, 0);
      }
      if (requestFlush) {
        requestFlush();
      }
    };
  }

  std::function<void()> requestFlush;

  double scale() const { return scale_.load(std::memory_order_relaxed); }
  UiSize size() const { return sizeForScale(scale()); }

  void setScale(double scale) {
    scale_.store(clampScale(scale), std::memory_order_relaxed);
  }

  void resize(double scale) {
    scale_.store(clampScale(scale), std::memory_order_relaxed);
    resizePending_.store(true, std::memory_order_relaxed);
  }

  bool open(void* parent) {
    std::unique_lock<std::mutex> lock(mutex_);
    if (thread_.joinable()) {
      return opened_;
    }
    parentWindow_ =
        parent ? static_cast<Window>(reinterpret_cast<uintptr_t>(parent)) : 0;
    opened_ = false;
    openFailed_ = false;
    quitting_ = false;
    thread_ = std::thread([this] { run(); });
    cv_.wait_for(lock, std::chrono::seconds(3),
                 [this] { return opened_ || openFailed_; });
    return opened_;
  }

  void close() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      quitting_ = true;
    }
    if (thread_.joinable()) {
      thread_.join();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    opened_ = false;
  }

  ~Editor() { close(); }

private:
  void run() {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
      std::lock_guard<std::mutex> lock(mutex_);
      openFailed_ = true;
      cv_.notify_all();
      return;
    }
    const int screen = DefaultScreen(dpy);
    const Window parent = parentWindow_ ? parentWindow_ : RootWindow(dpy, screen);
    UiSize current = size();

    XSetWindowAttributes attrs{};
    attrs.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                       PointerMotionMask | Button1MotionMask | ButtonMotionMask |
                       KeyPressMask;
    const Window win =
        XCreateWindow(dpy, parent, 0, 0, current.width, current.height, 0,
                      CopyFromParent, InputOutput, CopyFromParent, CWEventMask,
                      &attrs);
    const UiSize minSize = sizeForScale(kMinUiScale);
    const UiSize maxSize = sizeForScale(kMaxUiScale);
    XSizeHints hints{};
    hints.flags = PAspect | PMinSize | PMaxSize;
    hints.min_aspect.x = hints.max_aspect.x = kPanelWidth;
    hints.min_aspect.y = hints.max_aspect.y = kPanelHeight;
    hints.min_width = static_cast<int>(minSize.width);
    hints.min_height = static_cast<int>(minSize.height);
    hints.max_width = static_cast<int>(maxSize.width);
    hints.max_height = static_cast<int>(maxSize.height);
    XSetWMNormalHints(dpy, win, &hints);
    XStoreName(dpy, win, "Suite Bass");
    XMapRaised(dpy, win);
    XFlush(dpy);

    panel_.loadFont(bundleResourceDir());
    panel_.loadImages(bundleResourceDir());
    cairo_surface_t* windowSurface =
        cairo_xlib_surface_create(dpy, win, DefaultVisual(dpy, screen),
                                  current.width, current.height);
    cairo_surface_t* backing = nullptr;
    cairo_t* cr = nullptr;
    auto rebuild = [&]() {
      if (backing) {
        cairo_surface_destroy(backing);
      }
      if (cr) {
        cairo_destroy(cr);
      }
      backing = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, current.width,
                                           current.height);
      cr = cairo_create(backing);
    };
    rebuild();

    display_ = dpy;
    window_ = win;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      opened_ = true;
    }
    cv_.notify_all();

    while (true) {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (quitting_) {
          break;
        }
      }
      if (resizePending_.exchange(false, std::memory_order_relaxed)) {
        const UiSize want = size();
        if (want.width != current.width || want.height != current.height) {
          current = want;
          XResizeWindow(dpy, win, current.width, current.height);
          cairo_xlib_surface_set_size(windowSurface, current.width,
                                      current.height);
          rebuild();
        }
      }
      while (XPending(dpy) > 0) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        handleEvent(ev);
      }
      panel_.tick(shared_, state_);
      const int wantProgram = state_.program;
      const bool wantWarm = state_.warm;
      if (wantProgram != lastProgram_ || wantWarm != lastWarm_) {
        lastProgram_ = wantProgram;
        lastWarm_ = wantWarm;
        engine_.requestProgram(wantProgram, wantWarm);
        if (requestFlush) {
          requestFlush();
        }
      }
      cairo_save(cr);
      cairo_scale(cr, scale(), scale());
      panel_.draw(cr, shared_, state_);
      cairo_restore(cr);
      cairo_surface_flush(backing);
      cairo_t* xcr = cairo_create(windowSurface);
      cairo_set_source_surface(xcr, backing, 0, 0);
      cairo_pattern_set_filter(cairo_get_source(xcr), CAIRO_FILTER_NEAREST);
      cairo_paint(xcr);
      cairo_destroy(xcr);
      cairo_surface_flush(windowSurface);
      XFlush(dpy);
    }

    cairo_destroy(cr);
    cairo_surface_destroy(backing);
    cairo_surface_destroy(windowSurface);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    display_ = nullptr;
    window_ = 0;
    std::lock_guard<std::mutex> lock(mutex_);
    opened_ = false;
  }

  void handleEvent(const XEvent& ev) {
    const double s = scale();
    switch (ev.type) {
      case ButtonPress: {
        if (display_ && window_) {
          XSetInputFocus(display_, window_, RevertToParent, CurrentTime);
          XFlush(display_);
        }
        const bool fine = (ev.xbutton.state & ShiftMask) != 0;
        const double x = ev.xbutton.x / s;
        const double y = ev.xbutton.y / s;
        if (ev.xbutton.button == Button1) {
          panel_.pointerDown(shared_, state_, x, y, fine);
        } else if (ev.xbutton.button == Button4 ||
                   ev.xbutton.button == Button5) {
          panel_.pointerScroll(shared_, state_, x, y,
                               ev.xbutton.button == Button4 ? 1.0 : -1.0,
                               fine);
        }
        break;
      }
      case ButtonRelease:
        panel_.pointerUp();
        break;
      case MotionNotify: {
        const bool fine = (ev.xmotion.state & ShiftMask) != 0;
        panel_.pointerMove(shared_, state_, ev.xmotion.x / s,
                           ev.xmotion.y / s, fine);
        break;
      }
      default:
        break;
    }
  }

  Shared& shared_;
  Engine& engine_;
  PanelState state_;
  Panel panel_;
  std::atomic<double> scale_{1.0};
  std::atomic<bool> resizePending_{false};
  std::mutex mutex_;
  std::condition_variable cv_;
  Display* display_ = nullptr;
  Window window_ = 0;
  Window parentWindow_ = 0;
  bool opened_ = false;
  bool openFailed_ = false;
  bool quitting_ = false;
  int lastProgram_ = -1;
  bool lastWarm_ = false;
  std::thread thread_;
};

// ---------------------------------------------------------------------------
// Plugin
// ---------------------------------------------------------------------------

struct Plugin {
  clap_plugin_t plugin{};
  const clap_host_t* host = nullptr;
  Shared shared;
  Engine engine;
  Editor editor{shared, engine};
  std::vector<float> monoRight;
  std::atomic<bool> active{false};
};

const clap_plugin_descriptor_t kDescriptor = {
    CLAP_VERSION,
    kPluginId,
    kPluginName,
    kVendor,
    kUri,
    "",
    "",
    kVersion,
    "Modern interface for the Karoryfer Black And Blue Basses: a 5-string "
    "bass instrument with a live fretboard. Samples by Drogomir Smolken "
    "(CC0); SFZ engine by sfizz.",
    nullptr,
};

const char* const kFeatures[] = {CLAP_PLUGIN_FEATURE_INSTRUMENT,
                                 CLAP_PLUGIN_FEATURE_SYNTHESIZER,
                                 CLAP_PLUGIN_FEATURE_STEREO, nullptr};

Plugin* self(const clap_plugin_t* p) {
  return static_cast<Plugin*>(p->plugin_data);
}

template <size_t N>
void writeName(char (&dst)[N], const char* src) {
  std::strncpy(dst, src, N - 1);
  dst[N - 1] = '\0';
}

void paramText(uint32_t id, double value, char* out, uint32_t size) {
  if (id >= P_COUNT) {
    std::snprintf(out, size, "%.2f", value);
    return;
  }
  const ParamSpec& s = kParamSpecs[id];
  if (s.labels.count > 0) {
    const int i = std::clamp(static_cast<int>(value + 0.5), 0, s.labels.count - 1);
    std::snprintf(out, size, "%s", s.labels.names[i]);
    return;
  }
  switch (id) {
    case P_MONO:
    case P_LOW_STR:
      std::snprintf(out, size, "%s", value > 0.5 ? "On" : "Off");
      break;
    case P_OUTPUT: {
      const double db = 20.0 * std::log10(outputGain(static_cast<float>(value)));
      std::snprintf(out, size, "%+.1f dB", db);
      break;
    }
    default:
      std::snprintf(out, size, "%d%%", static_cast<int>(value * 100.0 + 0.5));
      break;
  }
}

bool paramFromText(uint32_t id, const char* text, double* value) {
  if (!text || id >= P_COUNT) {
    return false;
  }
  const ParamSpec& s = kParamSpecs[id];
  for (int i = 0; i < s.labels.count; ++i) {
    if (strcasecmp(text, s.labels.names[i]) == 0) {
      *value = i;
      return true;
    }
  }
  if (strcasecmp(text, "on") == 0 || strcasecmp(text, "yes") == 0) {
    *value = 1.0;
    return true;
  }
  if (strcasecmp(text, "off") == 0 || strcasecmp(text, "no") == 0) {
    *value = 0.0;
    return true;
  }
  char* end = nullptr;
  const double v = std::strtod(text, &end);
  if (end == text) {
    return false;
  }
  if (id == P_OUTPUT && (end[0] == '%')) {
    *value = v / 100.0;
  } else if (std::strstr(text, "dB") || std::strstr(text, "db")) {
    *value = std::clamp((v + 24.0) / 36.0, 0.0, 1.0);
  } else if (std::strstr(text, "%")) {
    *value = std::clamp(v / 100.0, 0.0, 1.0);
  } else {
    *value = v;
  }
  return true;
}

// --- Parameters -------------------------------------------------------------

uint32_t paramsCount(const clap_plugin_t*) { return P_COUNT; }

bool paramsInfo(const clap_plugin_t*, uint32_t index, clap_param_info_t* info) {
  if (index >= P_COUNT) {
    return false;
  }
  std::memset(info, 0, sizeof(*info));
  const ParamSpec& s = kParamSpecs[index];
  info->id = index;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE;
  if (s.stepped) info->flags |= CLAP_PARAM_IS_STEPPED;
  if (s.toggled) info->flags |= CLAP_PARAM_IS_STEPPED;
  info->min_value = s.min;
  info->max_value = s.max;
  info->default_value = s.def;
  writeName(info->name, s.name);
  writeName(info->module, s.module);
  return true;
}

bool paramsValue(const clap_plugin_t* p, clap_id id, double* value) {
  if (id >= P_COUNT) {
    return false;
  }
  *value = self(p)->shared.get(id);
  return true;
}

bool paramsValueToText(const clap_plugin_t*, clap_id id, double value,
                       char* out, uint32_t size) {
  if (id >= P_COUNT) {
    return false;
  }
  paramText(id, value, out, size);
  return true;
}

bool paramsTextToValue(const clap_plugin_t*, clap_id id, const char* text,
                       double* value) {
  return paramFromText(id, text, value);
}

void applyEvents(Plugin* s, const clap_input_events_t* in) {
  if (!in) return;
  const uint32_t count = in->size(in);
  for (uint32_t i = 0; i < count; ++i) {
    const clap_event_header_t* hdr = in->get(in, i);
    if (!hdr || hdr->space_id != CLAP_CORE_EVENT_SPACE_ID) {
      continue;
    }
    if (hdr->type == CLAP_EVENT_PARAM_VALUE) {
      const auto* pv = reinterpret_cast<const clap_event_param_value_t*>(hdr);
      if (pv->param_id < P_COUNT && !s->shared.isDirty(pv->param_id)) {
        s->shared.setFromHost(pv->param_id, pv->value);
      }
    } else if (hdr->type == CLAP_EVENT_NOTE_ON) {
      const auto* n = reinterpret_cast<const clap_event_note_t*>(hdr);
      const bool black = s->shared.get(P_PROGRAM) > 0.5;
      const bool legato = isLegatoKeyswitch(n->key);
      const bool normalKey = n->key == kNormalKey;
      const bool artic = black && isKeyswitch(n->key) && !normalKey;
      if (legato) {
        const int mode = legatoFromKeyswitch(n->key);
        s->shared.set(P_LEGATO, mode);
        s->engine.setLegatoMode(mode);
      } else if (normalKey) {
        s->shared.set(P_LEGATO, 0);
        s->shared.set(P_ARTIC, 0);
        s->engine.setLegatoMode(0);
      } else if (artic) {
        s->shared.set(P_ARTIC, articFromKeyswitch(n->key));
      } else {
        s->engine.noteOn(n->key, static_cast<int>(n->velocity * 127.0 + 0.5));
      }
    } else if (hdr->type == CLAP_EVENT_NOTE_OFF ||
               hdr->type == CLAP_EVENT_NOTE_CHOKE) {
      const auto* n = reinterpret_cast<const clap_event_note_t*>(hdr);
      const bool black = s->shared.get(P_PROGRAM) > 0.5;
      const bool legato = isLegatoKeyswitch(n->key);
      const bool normalKey = n->key == kNormalKey;
      const bool artic = black && isKeyswitch(n->key) && !normalKey;
      if (!legato && !normalKey && !artic) {
        s->engine.noteOff(n->key, static_cast<int>(n->velocity * 127.0 + 0.5));
      }
    } else if (hdr->type == CLAP_EVENT_MIDI) {
      const auto* m = reinterpret_cast<const clap_event_midi_t*>(hdr);
      const uint8_t status = m->data[0] & 0xF0;
      const bool black = s->shared.get(P_PROGRAM) > 0.5;
      const bool legato = isLegatoKeyswitch(m->data[1]);
      const bool normalKey = m->data[1] == kNormalKey;
      const bool artic = black && isKeyswitch(m->data[1]) && !normalKey;
      if (status == 0x90 && m->data[2] > 0) {
        if (legato) {
          const int mode = legatoFromKeyswitch(m->data[1]);
          s->shared.set(P_LEGATO, mode);
          s->engine.setLegatoMode(mode);
        } else if (normalKey) {
          s->shared.set(P_LEGATO, 0);
          s->shared.set(P_ARTIC, 0);
          s->engine.setLegatoMode(0);
        } else if (artic) {
          s->shared.set(P_ARTIC, articFromKeyswitch(m->data[1]));
        } else {
          s->engine.noteOn(m->data[1], m->data[2]);
        }
      } else if (status == 0x80 || (status == 0x90 && m->data[2] == 0)) {
        if (!legato && !normalKey && !artic) {
          s->engine.noteOff(m->data[1], m->data[2]);
        }
      } else if (status == 0xE0) {
        const int value = ((m->data[2] & 0x7F) << 7) | (m->data[1] & 0x7F);
        s->engine.pitchBend(static_cast<float>(value - 8192) / 8192.0f);
      } else if (status == 0xB0) {
        if (m->data[1] == 123 || m->data[1] == 120) {
          s->engine.allNotesOff();
        }
      }
    }
  }
}

void emitDirty(Plugin* s, const clap_output_events_t* out) {
  if (!out) return;
  for (uint32_t p = 0; p < P_COUNT; ++p) {
    if (!s->shared.takeDirty(p)) {
      continue;
    }
    clap_event_param_value_t ev{};
    ev.header.size = sizeof(ev);
    ev.header.time = 0;
    ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    ev.header.type = CLAP_EVENT_PARAM_VALUE;
    ev.param_id = p;
    ev.note_id = -1;
    ev.port_index = -1;
    ev.channel = -1;
    ev.key = -1;
    ev.value = s->shared.get(p);
    out->try_push(out, &ev.header);
  }
}

void paramsFlush(const clap_plugin_t* p, const clap_input_events_t* in,
                 const clap_output_events_t* out) {
  applyEvents(self(p), in);
  emitDirty(self(p), out);
}

const clap_plugin_params_t kParamsExt = {
    paramsCount,     paramsInfo,    paramsValue,
    paramsValueToText, paramsTextToValue, paramsFlush,
};

// --- Audio and note ports ---------------------------------------------------

uint32_t audioPortsCount(const clap_plugin_t*, bool isInput) {
  return isInput ? 0 : 1;
}

bool audioPortsInfo(const clap_plugin_t*, uint32_t index, bool isInput,
                    clap_audio_port_info_t* info) {
  if (isInput || index != 0) {
    return false;
  }
  std::memset(info, 0, sizeof(*info));
  info->id = 0;
  info->channel_count = 2;
  info->port_type = CLAP_PORT_STEREO;
  info->in_place_pair = CLAP_INVALID_ID;
  info->flags = CLAP_AUDIO_PORT_IS_MAIN;
  writeName(info->name, "Output");
  return true;
}

const clap_plugin_audio_ports_t kAudioPortsExt = {audioPortsCount,
                                                  audioPortsInfo};

uint32_t notePortsCount(const clap_plugin_t*, bool isInput) {
  return isInput ? 1 : 0;
}

bool notePortsInfo(const clap_plugin_t*, uint32_t index, bool isInput,
                   clap_note_port_info_t* info) {
  if (!isInput || index != 0) {
    return false;
  }
  std::memset(info, 0, sizeof(*info));
  info->id = 0;
  // Pitch bend and CC are MIDI-only in CLAP. Advertising the CLAP dialect
  // alone makes hosts drop them, so accept both and prefer MIDI.
  info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
  info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
  writeName(info->name, "Notes");
  return true;
}

const clap_plugin_note_ports_t kNotePortsExt = {notePortsCount, notePortsInfo};

// --- State ------------------------------------------------------------------

bool stateSave(const clap_plugin_t* p, const clap_ostream_t* stream) {
  Plugin* s = self(p);
  double values[P_COUNT];
  for (uint32_t i = 0; i < P_COUNT; ++i) {
    values[i] = s->shared.get(i);
  }
  if (stream->write(stream, values, sizeof(values)) !=
      static_cast<int64_t>(sizeof(values))) {
    return false;
  }
  const double scale = s->editor.scale();
  return stream->write(stream, &scale, sizeof(scale)) ==
         static_cast<int64_t>(sizeof(scale));
}

bool stateLoad(const clap_plugin_t* p, const clap_istream_t* stream) {
  Plugin* s = self(p);
  double values[P_COUNT] = {};
  if (stream->read(stream, values, sizeof(values)) !=
      static_cast<int64_t>(sizeof(values))) {
    return false;
  }
  for (uint32_t i = 0; i < P_COUNT; ++i) {
    s->shared.setFromHost(i, values[i]);
  }
  double scale = 0.0;
  if (stream->read(stream, &scale, sizeof(scale)) ==
          static_cast<int64_t>(sizeof(scale)) &&
      scale > 0.0) {
    s->editor.resize(scale);
  }
  return true;
}

const clap_plugin_state_t kStateExt = {stateSave, stateLoad};

// --- GUI --------------------------------------------------------------------

bool guiIsApiSupported(const clap_plugin_t*, const char* api, bool isFloating) {
  return !isFloating && api && std::strcmp(api, CLAP_WINDOW_API_X11) == 0;
}

bool guiGetPreferredApi(const clap_plugin_t*, const char** api, bool* isFloating) {
  *api = CLAP_WINDOW_API_X11;
  *isFloating = false;
  return true;
}

bool guiCreate(const clap_plugin_t*, const char*, bool) {
  // The window is created on set_parent, where the host gives us its parent.
  return true;
}

void guiDestroy(const clap_plugin_t* p) { self(p)->editor.close(); }

bool guiSetScale(const clap_plugin_t* p, double scale) {
  self(p)->editor.setScale(scale);
  return true;
}

bool guiGetSize(const clap_plugin_t* p, uint32_t* width, uint32_t* height) {
  const UiSize s = self(p)->editor.size();
  *width = s.width;
  *height = s.height;
  return true;
}

bool guiCanResize(const clap_plugin_t*) { return true; }

bool guiGetResizeHints(const clap_plugin_t*, clap_gui_resize_hints_t* hints) {
  hints->can_resize_horizontally = true;
  hints->can_resize_vertically = true;
  hints->preserve_aspect_ratio = true;
  hints->aspect_ratio_width = kPanelWidth;
  hints->aspect_ratio_height = kPanelHeight;
  return true;
}

bool guiAdjustSize(const clap_plugin_t* p, uint32_t* width, uint32_t* height) {
  const UiSize s = snapSize(*width, *height);
  *width = s.width;
  *height = s.height;
  return true;
}

bool guiSetSize(const clap_plugin_t* p, uint32_t width, uint32_t height) {
  self(p)->editor.resize(scaleForRequest(width, height));
  return true;
}

bool guiSetParent(const clap_plugin_t* p, const clap_window_t* window) {
  if (!window || std::strcmp(window->api, CLAP_WINDOW_API_X11) != 0) {
    return false;
  }
  return self(p)->editor.open(
      reinterpret_cast<void*>(static_cast<uintptr_t>(window->x11)));
}

bool guiSetTransient(const clap_plugin_t*, const clap_window_t*) { return true; }

void guiSuggestTitle(const clap_plugin_t*, const char*) {}

bool guiShow(const clap_plugin_t*) { return true; }
bool guiHide(const clap_plugin_t*) { return true; }

const clap_plugin_gui_t kGuiExt = {
    guiIsApiSupported, guiGetPreferredApi, guiCreate, guiDestroy, guiSetScale,
    guiGetSize, guiCanResize, guiGetResizeHints, guiAdjustSize, guiSetSize,
    guiSetParent, guiSetTransient, guiSuggestTitle, guiShow, guiHide,
};

// --- Lifecycle --------------------------------------------------------------

bool pluginInit(const clap_plugin_t*) { return true; }

void pluginDestroy(const clap_plugin_t* p) { delete self(p); }

bool pluginActivate(const clap_plugin_t* p, double sampleRate, uint32_t,
                    uint32_t maxBlock) {
  Plugin* s = self(p);
  s->engine.setShared(&s->shared);
  s->engine.prepare(sampleRate, static_cast<int>(maxBlock));
  const Params params = paramsFrom(s->shared);
  s->engine.requestProgram(params.program, params.warm);
  s->active.store(true, std::memory_order_relaxed);
  return true;
}

void pluginDeactivate(const clap_plugin_t* p) {
  Plugin* s = self(p);
  s->engine.shutdown();
  s->shared.libraryState.store(0, std::memory_order_relaxed);
  s->active.store(false, std::memory_order_relaxed);
}

bool pluginStartProcessing(const clap_plugin_t*) { return true; }
void pluginStopProcessing(const clap_plugin_t*) {}
void pluginReset(const clap_plugin_t* p) { self(p)->engine.allNotesOff(); }

clap_process_status pluginProcess(const clap_plugin_t* p,
                                  const clap_process_t* proc) {
  Plugin* s = self(p);
  if (!proc) return CLAP_PROCESS_CONTINUE;
  const uint32_t frames = proc->frames_count;
  if (proc->transport) {
    s->engine.setTempo(proc->transport->tempo);
  }
  if (proc->in_events) {
    applyEvents(s, proc->in_events);
  }
  emitDirty(s, proc->out_events);

  if (proc->audio_outputs_count == 0) {
    return CLAP_PROCESS_CONTINUE;
  }
  const clap_audio_buffer_t& outBuf = proc->audio_outputs[0];
  if (!outBuf.data32 || !outBuf.data32[0]) {
    return CLAP_PROCESS_CONTINUE;
  }
  float* left = outBuf.data32[0];
  float* right = nullptr;
  if (outBuf.channel_count > 1 && outBuf.data32[1]) {
    right = outBuf.data32[1];
  } else {
    if (s->monoRight.size() < frames) {
      s->monoRight.resize(frames);
    }
    right = s->monoRight.data();
  }
  s->engine.process(left, right, static_cast<int>(frames));
  return CLAP_PROCESS_CONTINUE;
}

uint32_t noteNameCount(const clap_plugin_t*) {
  return static_cast<uint32_t>(kNoteNameCount);
}

bool noteNameGet(const clap_plugin_t*, uint32_t index,
                 clap_note_name_t* out) {
  if (index >= static_cast<uint32_t>(kNoteNameCount) || !out) {
    return false;
  }
  std::memset(out, 0, sizeof(*out));
  writeName(out->name, kNoteNameNames[index]);
  out->port = -1;
  out->key = static_cast<int16_t>(kNoteNameKeys[index]);
  out->channel = -1;
  return true;
}

const clap_plugin_note_name_t kNoteNameExt = {noteNameCount, noteNameGet};

const void* pluginGetExtension(const clap_plugin_t*, const char* id) {
  if (std::strcmp(id, CLAP_EXT_PARAMS) == 0) return &kParamsExt;
  if (std::strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &kAudioPortsExt;
  if (std::strcmp(id, CLAP_EXT_NOTE_PORTS) == 0) return &kNotePortsExt;
  if (std::strcmp(id, CLAP_EXT_NOTE_NAME) == 0) return &kNoteNameExt;
  if (std::strcmp(id, CLAP_EXT_STATE) == 0) return &kStateExt;
  if (std::strcmp(id, CLAP_EXT_GUI) == 0) return &kGuiExt;
  return nullptr;
}

void pluginOnMainThread(const clap_plugin_t*) {}

Plugin* createPlugin(const clap_host_t* host) {
  Plugin* s = new Plugin();
  s->host = host;
  s->plugin.desc = &kDescriptor;
  s->plugin.plugin_data = s;
  s->plugin.init = pluginInit;
  s->plugin.destroy = pluginDestroy;
  s->plugin.activate = pluginActivate;
  s->plugin.deactivate = pluginDeactivate;
  s->plugin.start_processing = pluginStartProcessing;
  s->plugin.stop_processing = pluginStopProcessing;
  s->plugin.reset = pluginReset;
  s->plugin.process = pluginProcess;
  s->plugin.get_extension = pluginGetExtension;
  s->plugin.on_main_thread = pluginOnMainThread;
  s->editor.setScale(fitScaleForScreen());
  s->engine.setShared(&s->shared);
  s->editor.requestFlush = [s] {
    if (s->host && s->host->request_process) {
      s->host->request_process(s->host);
    }
  };
  return s;
}

uint32_t factoryCount(const clap_plugin_factory_t*) { return 1; }

const clap_plugin_descriptor_t* factoryDescriptor(const clap_plugin_factory_t*,
                                                  uint32_t index) {
  return index == 0 ? &kDescriptor : nullptr;
}

const clap_plugin_t* factoryCreate(const clap_plugin_factory_t*,
                                   const clap_host_t* host, const char* id) {
  if (std::strcmp(id, kPluginId) != 0) {
    return nullptr;
  }
  return &createPlugin(host)->plugin;
}

const clap_plugin_factory_t kFactory = {factoryCount, factoryDescriptor,
                                        factoryCreate};

bool entryInit(const char*) { return true; }
void entryDeinit() {}

const void* entryGetFactory(const char* factoryId) {
  return std::strcmp(factoryId, CLAP_PLUGIN_FACTORY_ID) == 0 ? &kFactory
                                                             : nullptr;
}

} // namespace
} // namespace suite

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    CLAP_VERSION,
    suite::entryInit,
    suite::entryDeinit,
    suite::entryGetFactory,
};
