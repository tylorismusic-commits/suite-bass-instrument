// Suite Bass — LV2 instrument
// SPDX-License-Identifier: GPL-3.0-or-later

#include <lv2/atom/atom.h>
#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/midi/midi.h>
#include <lv2/urid/urid.h>

#include <cmath>
#include <cstring>

#include "engine.hpp"
#include "params.hpp"
#include "version.hpp"

namespace {

constexpr const char* kPluginUri = suite::kUri;

enum Port : uint32_t {
  PORT_OUT_L = 0,
  PORT_OUT_R = 1,
  PORT_MIDI_IN = 2,
  PORT_FIRST_PARAM = 3,
  PORT_OUT_PEAK_L = PORT_FIRST_PARAM + suite::P_COUNT,
  PORT_OUT_PEAK_R,
  PORT_LIBRARY_STATE,
  PORT_LOADED_PROGRAM,
  PORT_NOTE_LAST,
  PORT_NOTE_VELOCITY,
  PORT_NOTE_TRIGGER,
  PORT_NOTE_GATE,
  PORT_OUT_LEVEL,
  PORT_COUNT
};

struct Uris {
  LV2_URID midiEvent = 0;
};

struct Plugin {
  float sampleRate = 48000.0f;
  float lastPort[suite::P_COUNT] = {};
  bool portsSeen = false;
  suite::Shared shared;
  suite::Engine engine;

  float* ports[PORT_COUNT] = {};
  float* outL = nullptr;
  float* outR = nullptr;
  const LV2_Atom_Sequence* midiIn = nullptr;
  float* outPeakL = nullptr;
  float* outPeakR = nullptr;
  float* libraryState = nullptr;
  float* loadedProgram = nullptr;
  float* noteLast = nullptr;
  float* noteTrigger = nullptr;
  float* noteVelocity = nullptr;
  float* noteGate = nullptr;
  float* outLevel = nullptr;

  Uris uris;
  int lastNote = -1;
  float trigger = 0.0f;

  void noteOn(int note, int vel) {
    engine.noteOn(note, vel);
    lastNote = note;
    trigger += 1.0f;
    if (noteLast) *noteLast = static_cast<float>(note);
    if (noteTrigger) *noteTrigger = trigger;
    if (noteVelocity) *noteVelocity = static_cast<float>(vel) / 127.0f;
    if (noteGate) *noteGate = 1.0f;
  }

  void noteOff(int note) {
    engine.noteOff(note, 0);
    if (note == lastNote && noteGate) *noteGate = 0.0f;
  }
};

LV2_Handle instantiate(const LV2_Descriptor*, double rate, const char*,
                       const LV2_Feature* const* features) {
  auto* p = new Plugin();
  p->sampleRate = static_cast<float>(rate);
  for (const LV2_Feature* const* f = features; f && *f; ++f) {
    if (std::strcmp((*f)->URI, LV2_URID__map) == 0 && (*f)->data) {
      const auto* map = static_cast<const LV2_URID_Map*>((*f)->data);
      p->uris.midiEvent = map->map(map->handle, LV2_MIDI__MidiEvent);
    }
  }
  p->engine.setShared(&p->shared);
  p->engine.prepare(rate, 2048);
  const suite::Params params = suite::paramsFrom(p->shared);
  p->engine.requestProgram(params.program, params.warm);
  return p;
}

void connectPort(LV2_Handle handle, uint32_t port, void* data) {
  auto* p = static_cast<Plugin*>(handle);
  if (port >= PORT_COUNT) {
    return;
  }
  float* fp = static_cast<float*>(data);
  p->ports[port] = fp;
  switch (port) {
    case PORT_OUT_L: p->outL = fp; break;
    case PORT_OUT_R: p->outR = fp; break;
    case PORT_MIDI_IN: p->midiIn = static_cast<const LV2_Atom_Sequence*>(data); break;
    case PORT_OUT_PEAK_L: p->outPeakL = fp; break;
    case PORT_OUT_PEAK_R: p->outPeakR = fp; break;
    case PORT_LIBRARY_STATE: p->libraryState = fp; break;
    case PORT_LOADED_PROGRAM: p->loadedProgram = fp; break;
    case PORT_NOTE_LAST: p->noteLast = fp; break;
    case PORT_NOTE_VELOCITY: p->noteVelocity = fp; break;
    case PORT_NOTE_TRIGGER: p->noteTrigger = fp; break;
    case PORT_NOTE_GATE: p->noteGate = fp; break;
    case PORT_OUT_LEVEL: p->outLevel = fp; break;
    default: break;
  }
}

void activate(LV2_Handle handle) {
  auto* p = static_cast<Plugin*>(handle);
  p->engine.allNotesOff();
}

void deactivate(LV2_Handle handle) {
  auto* p = static_cast<Plugin*>(handle);
  p->engine.allNotesOff();
}

void run(LV2_Handle handle, uint32_t frames) {
  auto* p = static_cast<Plugin*>(handle);
  if (!p->outL) {
    return;
  }
  if (!p->outR) {
    p->outR = p->outL;
  }

  for (uint32_t i = 0; i < suite::P_COUNT; ++i) {
    float* v = p->ports[PORT_FIRST_PARAM + i];
    if (!v) {
      continue;
    }
    if (!p->portsSeen || *v != p->lastPort[i]) {
      p->shared.setFromHost(i, static_cast<double>(*v));
      p->lastPort[i] = *v;
    }
  }
  p->portsSeen = true;

  if (p->midiIn) {
    LV2_ATOM_SEQUENCE_FOREACH(p->midiIn, ev) {
      if (ev->body.type != p->uris.midiEvent || ev->body.size < 3) {
        continue;
      }
      const uint8_t* d = reinterpret_cast<const uint8_t*>(ev + 1);
      const uint8_t status = d[0] & 0xF0;
      if (status == 0x90 && d[2] > 0) {
        p->noteOn(d[1], d[2]);
      } else if (status == 0x80 || (status == 0x90 && d[2] == 0)) {
        p->noteOff(d[1]);
      } else if (status == 0xB0 && (d[1] == 123 || d[1] == 120)) {
        p->engine.allNotesOff();
        if (p->noteGate) *p->noteGate = 0.0f;
      }
    }
  }

  p->engine.process(p->outL, p->outR, static_cast<int>(frames));

  const float peak = p->shared.outPeak.load(std::memory_order_relaxed);
  if (p->outLevel) *p->outLevel = peak;
  const float db = peak > 1.0e-9f ? 20.0f * std::log10(peak) : -120.0f;
  if (p->outPeakL) *p->outPeakL = db;
  if (p->outPeakR) *p->outPeakR = db;
  if (p->libraryState) {
    *p->libraryState = static_cast<float>(p->shared.libraryState.load());
  }
  if (p->loadedProgram) {
    *p->loadedProgram = static_cast<float>(p->shared.loadedProgram.load());
  }
}

void cleanup(LV2_Handle handle) {
  auto* p = static_cast<Plugin*>(handle);
  p->engine.shutdown();
  delete p;
}

const LV2_Descriptor kDescriptor = {
    kPluginUri,
    instantiate,
    connectPort,
    activate,
    run,
    deactivate,
    cleanup,
    nullptr,
};

} // namespace

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index) {
  return index == 0 ? &kDescriptor : nullptr;
}
