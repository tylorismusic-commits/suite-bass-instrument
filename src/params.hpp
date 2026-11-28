// Suite Bass — params.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Parameter ids are the CLAP ids and the LV2 control-port order.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace suite {

enum ParamId : uint32_t {
  P_PROGRAM = 0,   // 0 = Blue, 1 = Black
  P_WARM,          // lower-velocity layers only
  P_ARTIC,         // black keyswitch: Pluck/Ghost/Staccato/BTB/BTB Open
  P_MONO,
  P_LOW_STR,       // blue: digital (on) / physically tuned (off)
  P_SWELL,
  P_PREROLL,
  P_HUMANIZE,
  P_RELEASE,
  P_CUTOFF,
  P_RESONANCE,
  P_VELTRACK,
  P_FENV,
  P_FATTACK,
  P_FDECAY,
  P_WOBBLE,
  P_VIB_DEPTH,
  P_VIB_SPEED,
  P_VIB_DELAY,
  P_VIB_FADE,
  P_TREMOLO,
  P_UNISON,
  P_WIDTH,
  P_OUTPUT,
  P_LEGATO,        // Off / Slide / Hammer-Pull / Auto
  P_ALT_PICK,      // Off / 1-8 / 1-16 / 1-32
  P_COUNT
};

struct Labels {
  const char* const* names = nullptr;
  int count = 0;
};

struct ParamSpec {
  const char* symbol;
  const char* name;
  const char* module;
  double min;
  double max;
  double def;
  bool stepped;
  bool hidden;
  bool toggled;
  const char* unit;
  Labels labels;
};

inline constexpr const char* kProgramLabels[] = {"Blue", "Black"};
inline constexpr const char* kArticLabels[] = {"Pluck", "Ghost", "Staccato",
                                               "Behind bridge",
                                               "Behind bridge open"};
inline constexpr const char* kWarmLabels[] = {"Normal", "Warm"};
inline constexpr const char* kLegatoLabels[] = {"Off", "Slide", "Hammer/Pull",
                                                 "Auto"};
inline constexpr const char* kAltPickLabels[] = {"Off", "1/8", "1/16", "1/32"};

template <size_t N>
constexpr Labels labels(const char* const (&names)[N]) {
  return {names, static_cast<int>(N)};
}

inline constexpr ParamSpec kParamSpecs[P_COUNT] = {
    {"program", "Bass", "Bass", 0.0, 1.0, 0.0, true, false, false, nullptr,
     labels(kProgramLabels)},
    {"warm", "Warm", "Bass", 0.0, 1.0, 0.0, true, false, true, nullptr,
     labels(kWarmLabels)},
    {"artic", "Articulation", "Bass", 0.0, 4.0, 0.0, true, false, false,
     nullptr, labels(kArticLabels)},
    {"mono", "Mono", "Bass", 0.0, 1.0, 0.0, true, false, true, nullptr, {}},
    {"low_str", "Low String", "Bass", 0.0, 1.0, 0.0, true, false, true, nullptr,
     {}},
    {"swell", "Swell", "Performance", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"preroll", "Preroll", "Performance", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"humanize", "Humanize", "Performance", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"release", "Release", "Performance", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"cutoff", "Cutoff", "Filter", 0.0, 1.0, 1.0, false, false, false, nullptr,
     {}},
    {"resonance", "Resonance", "Filter", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"veltrack", "Vel Track", "Filter", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"fenv", "Filter Env", "Filter", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"fattack", "Filter Attack", "Filter", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"fdecay", "Filter Decay", "Filter", 0.0, 1.0, 40.0 / 127.0, false, false,
     false, nullptr, {}},
    {"wobble", "Wobble", "Filter", 0.0, 1.0, 0.0, false, false, false, nullptr,
     {}},
    {"vib_depth", "Vibrato Depth", "Vibrato", 0.0, 1.0, 0.0, false, false,
     false, nullptr, {}},
    {"vib_speed", "Vibrato Speed", "Vibrato", 0.0, 1.0, 50.0 / 127.0, false,
     false, false, nullptr, {}},
    {"vib_delay", "Vibrato Delay", "Vibrato", 0.0, 1.0, 45.0 / 127.0, false,
     false, false, nullptr, {}},
    {"vib_fade", "Vibrato Fade", "Vibrato", 0.0, 1.0, 45.0 / 127.0, false,
     false, false, nullptr, {}},
    {"tremolo", "Tremolo", "Vibrato", 0.0, 1.0, 0.0, false, false, false,
     nullptr, {}},
    {"unison", "Unison", "Space", 0.0, 1.0, 0.0, false, false, false, nullptr,
     {}},
    {"width", "Width", "Space", 0.0, 1.0, 1.0, false, false, false, nullptr, {}},
    {"output", "Output", "Output", 0.0, 1.0, 2.0 / 3.0, false, false, false,
     "dB", {}},
    {"legato", "Legato", "Performance", 0.0, 3.0, 0.0, true, false, false,
     nullptr, labels(kLegatoLabels)},
    {"alt_pick", "Alt Pick", "Performance", 0.0, 3.0, 0.0, true, false,
     false, nullptr, labels(kAltPickLabels)},
};

static_assert(sizeof(kParamSpecs) / sizeof(kParamSpecs[0]) == P_COUNT,
              "kParamSpecs must cover every parameter id");

class Shared {
public:
  Shared() {
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      values_[p].store(kParamSpecs[p].def, std::memory_order_relaxed);
      dirty_[p].store(false, std::memory_order_relaxed);
    }
    for (int n = 0; n < 128; ++n) {
      noteTriggers_[n].store(0, std::memory_order_relaxed);
      noteVelocities_[n].store(0, std::memory_order_relaxed);
    }
    activeLow_.store(0, std::memory_order_relaxed);
    activeHigh_.store(0, std::memory_order_relaxed);
  }

  double get(uint32_t p) const noexcept {
    return values_[p].load(std::memory_order_relaxed);
  }

  void set(uint32_t p, double v) noexcept {
    if (!std::isfinite(v)) {
      return;
    }
    const ParamSpec& s = kParamSpecs[p];
    v = std::min(std::max(v, s.min), s.max);
    if (s.stepped) {
      v = static_cast<double>(static_cast<int>(v + 0.5));
    }
    values_[p].store(v, std::memory_order_relaxed);
    dirty_[p].store(true, std::memory_order_release);
  }

  void setFromHost(uint32_t p, double v) noexcept {
    if (!std::isfinite(v)) {
      return;
    }
    const ParamSpec& s = kParamSpecs[p];
    v = std::min(std::max(v, s.min), s.max);
    if (s.stepped) {
      v = static_cast<double>(static_cast<int>(v + 0.5));
    }
    values_[p].store(v, std::memory_order_relaxed);
  }

  bool takeDirty(uint32_t p) noexcept {
    return dirty_[p].exchange(false, std::memory_order_acquire);
  }
  bool isDirty(uint32_t p) const noexcept {
    return dirty_[p].load(std::memory_order_acquire);
  }

  void noteOnUi(int note, int velocity) noexcept {
    if (note < 0 || note >= 128) {
      return;
    }
    noteVelocities_[note].store(static_cast<uint32_t>(velocity),
                                std::memory_order_relaxed);
    noteTriggers_[note].fetch_add(1, std::memory_order_release);
    if (note < 64) {
      activeLow_.fetch_or(1ull << note, std::memory_order_release);
    } else {
      activeHigh_.fetch_or(1ull << (note - 64), std::memory_order_release);
    }
  }

  void noteOffUi(int note) noexcept {
    if (note < 0 || note >= 128) {
      return;
    }
    if (note < 64) {
      activeLow_.fetch_and(~(1ull << note), std::memory_order_release);
    } else {
      activeHigh_.fetch_and(~(1ull << (note - 64)), std::memory_order_release);
    }
  }

  void allNotesOffUi() noexcept {
    activeLow_.store(0, std::memory_order_release);
    activeHigh_.store(0, std::memory_order_release);
  }

  uint64_t activeLow() const noexcept {
    return activeLow_.load(std::memory_order_acquire);
  }
  uint64_t activeHigh() const noexcept {
    return activeHigh_.load(std::memory_order_acquire);
  }
  uint32_t triggerCount(int note) const noexcept {
    return noteTriggers_[note].load(std::memory_order_acquire);
  }
  uint32_t noteVelocity(int note) const noexcept {
    return noteVelocities_[note].load(std::memory_order_relaxed);
  }

  // UI/status shared between the loader thread and the editor.
  std::atomic<int> libraryState{0};    // 0 unknown, 1 loading, 2 ready, 3 missing
  std::atomic<int> loadedProgram{-1};  // program index that is actually loaded
  std::atomic<float> outPeak{0.0f};

private:
  std::atomic<double> values_[P_COUNT];
  std::atomic<bool> dirty_[P_COUNT];
  std::atomic<uint32_t> noteTriggers_[128];
  std::atomic<uint32_t> noteVelocities_[128];
  std::atomic<uint64_t> activeLow_{0};
  std::atomic<uint64_t> activeHigh_{0};
};

struct Params {
  int program = 0;
  bool warm = false;
  int artic = 0;
  int legato = 0;
  int altPick = 0;
  bool mono = false;
  bool lowStr = false;
  float swell = 0.0f;
  float preroll = 0.0f;
  float humanize = 0.0f;
  float release = 0.0f;
  float cutoff = 1.0f;
  float resonance = 0.0f;
  float veltrack = 0.0f;
  float fenv = 0.0f;
  float fattack = 0.0f;
  float fdecay = 40.0f / 127.0f;
  float wobble = 0.0f;
  float vibDepth = 0.0f;
  float vibSpeed = 50.0f / 127.0f;
  float vibDelay = 45.0f / 127.0f;
  float vibFade = 45.0f / 127.0f;
  float tremolo = 0.0f;
  float unison = 0.0f;
  float width = 1.0f;
  float output = 0.5f;
};

inline Params paramsFrom(const Shared& s) noexcept {
  Params p;
  p.program = static_cast<int>(s.get(P_PROGRAM) + 0.5);
  p.warm = s.get(P_WARM) > 0.5;
  p.artic = static_cast<int>(s.get(P_ARTIC) + 0.5);
  p.legato = static_cast<int>(s.get(P_LEGATO) + 0.5);
  p.altPick = static_cast<int>(s.get(P_ALT_PICK) + 0.5);
  p.mono = s.get(P_MONO) > 0.5;
  p.lowStr = s.get(P_LOW_STR) > 0.5;
  p.swell = static_cast<float>(s.get(P_SWELL));
  p.preroll = static_cast<float>(s.get(P_PREROLL));
  p.humanize = static_cast<float>(s.get(P_HUMANIZE));
  p.release = static_cast<float>(s.get(P_RELEASE));
  p.cutoff = static_cast<float>(s.get(P_CUTOFF));
  p.resonance = static_cast<float>(s.get(P_RESONANCE));
  p.veltrack = static_cast<float>(s.get(P_VELTRACK));
  p.fenv = static_cast<float>(s.get(P_FENV));
  p.fattack = static_cast<float>(s.get(P_FATTACK));
  p.fdecay = static_cast<float>(s.get(P_FDECAY));
  p.wobble = static_cast<float>(s.get(P_WOBBLE));
  p.vibDepth = static_cast<float>(s.get(P_VIB_DEPTH));
  p.vibSpeed = static_cast<float>(s.get(P_VIB_SPEED));
  p.vibDelay = static_cast<float>(s.get(P_VIB_DELAY));
  p.vibFade = static_cast<float>(s.get(P_VIB_FADE));
  p.tremolo = static_cast<float>(s.get(P_TREMOLO));
  p.unison = static_cast<float>(s.get(P_UNISON));
  p.width = static_cast<float>(s.get(P_WIDTH));
  p.output = static_cast<float>(s.get(P_OUTPUT));
  return p;
}

inline int ccOf(float v) noexcept {
  return std::min(127, std::max(0, static_cast<int>(v * 127.0f + 0.5f)));
}

inline float outputGain(float v) noexcept {
  // -24 .. +12 dB, 0 dB at two-thirds travel.
  const float db = -24.0f + 36.0f * std::min(std::max(v, 0.0f), 1.0f);
  return std::pow(10.0f, db / 20.0f);
}

} // namespace suite
