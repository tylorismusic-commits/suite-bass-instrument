// Suite Bass — minimal LV2 instrument host test
// SPDX-License-Identifier: GPL-3.0-or-later
#include <lv2/atom/atom.h>
#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/midi/midi.h>
#include <lv2/urid/urid.h>

#include <dlfcn.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "params.hpp"

namespace {

int gFailures = 0;

struct UridMap {
  std::unordered_map<std::string, LV2_URID> map;
  LV2_URID next = 1;
};

LV2_URID mapUri(LV2_URID_Map_Handle handle, const char* uri) {
  auto* m = static_cast<UridMap*>(handle);
  auto it = m->map.find(uri);
  if (it != m->map.end()) return it->second;
  const LV2_URID id = m->next++;
  m->map.emplace(uri, id);
  return id;
}

enum Port : uint32_t {
  OUT_L = 0,
  OUT_R = 1,
  MIDI_IN = 2,
  FIRST_PARAM = 3,
  OUT_PEAK_L = FIRST_PARAM + suite::P_COUNT,
  OUT_PEAK_R,
  LIBRARY_STATE,
  LOADED_PROGRAM,
  NOTE_LAST,
  NOTE_VELOCITY,
  NOTE_TRIGGER,
  NOTE_GATE,
  OUT_LEVEL,
  PORT_COUNT
};

bool check(bool ok, const char* what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++gFailures;
  }
  return ok;
}

} // namespace

int main(int argc, char** argv) {
  const char* path =
      argc > 1 ? argv[1] : "build/lv2/suite-bass.lv2/suite_bass.so";
  void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!check(lib != nullptr, dlerror())) return 1;
  auto* descFn = reinterpret_cast<const LV2_Descriptor* (*)(uint32_t)>(
      dlsym(lib, "lv2_descriptor"));
  if (!check(descFn != nullptr, "lv2_descriptor")) return 1;
  const LV2_Descriptor* desc = descFn(0);
  if (!check(desc != nullptr, "descriptor")) return 1;
  std::printf("loaded LV2: %s\n", desc->URI);

  UridMap urids;
  LV2_URID_Map map{&urids, mapUri};
  const LV2_Feature mapFeature{LV2_URID__map, &map};
  const LV2_Feature* features[] = {&mapFeature, nullptr};

  const LV2_URID seqType =
      mapUri(&urids, "http://lv2plug.in/ns/ext/atom#Sequence");
  const LV2_URID midiType =
      mapUri(&urids, "http://lv2plug.in/ns/ext/midi#MidiEvent");

  LV2_Handle handle = desc->instantiate(desc, 48000.0, path, features);
  if (!check(handle != nullptr, "instantiate")) return 1;

  std::vector<float> outL(512), outR(512);
  float params[suite::P_COUNT];
  for (uint32_t i = 0; i < suite::P_COUNT; ++i) {
    params[i] = static_cast<float>(suite::kParamSpecs[i].def);
  }
  float peakL = 0, peakR = 0, libraryState = 0, loadedProgram = -1;
  float noteLast = -1, noteTrigger = 0, noteVelocity = 0, noteGate = 0;
  float outLevel = 0;

  alignas(8) uint8_t midiBuf[1024] = {};
  auto* seq = reinterpret_cast<LV2_Atom_Sequence*>(midiBuf);
  seq->atom.type = seqType;
  seq->atom.size = sizeof(LV2_Atom_Sequence_Body);
  lv2_atom_sequence_clear(seq);

  desc->connect_port(handle, OUT_L, outL.data());
  desc->connect_port(handle, OUT_R, outR.data());
  desc->connect_port(handle, MIDI_IN, seq);
  for (uint32_t i = 0; i < suite::P_COUNT; ++i) {
    desc->connect_port(handle, FIRST_PARAM + i, &params[i]);
  }
  desc->connect_port(handle, OUT_PEAK_L, &peakL);
  desc->connect_port(handle, OUT_PEAK_R, &peakR);
  desc->connect_port(handle, LIBRARY_STATE, &libraryState);
  desc->connect_port(handle, LOADED_PROGRAM, &loadedProgram);
  desc->connect_port(handle, NOTE_LAST, &noteLast);
  desc->connect_port(handle, NOTE_TRIGGER, &noteTrigger);
  desc->connect_port(handle, NOTE_VELOCITY, &noteVelocity);
  desc->connect_port(handle, NOTE_GATE, &noteGate);
  desc->connect_port(handle, OUT_LEVEL, &outLevel);

  desc->activate(handle);
  float peak = 0;
  for (int block = 0; block < 3000; ++block) {
    lv2_atom_sequence_clear(seq);
    if ((block % 100) == 0 && block > 0) {
      uint8_t eventBuffer[sizeof(LV2_Atom_Event) + 3] = {};
      auto* event = reinterpret_cast<LV2_Atom_Event*>(eventBuffer);
      event->time.frames = 0;
      event->body.size = 3;
      event->body.type = midiType;
      const uint8_t data[3] = {0x90, 35, 100};
      std::memcpy(eventBuffer + sizeof(LV2_Atom_Event), data, 3);
      lv2_atom_sequence_append_event(
          seq, sizeof(midiBuf) - sizeof(LV2_Atom), event);
    }
    desc->run(handle, 512);
    for (int i = 0; i < 512; ++i) {
      if (!std::isfinite(outL[i]) || !std::isfinite(outR[i])) {
        check(false, "finite output");
        break;
      }
      peak = std::max(peak, std::fabs(outL[i]));
    }
    if (peak > 0.001f) break;
    usleep(4000);
  }
  std::printf("state=%.0f program=%.0f note=%.0f trigger=%.0f peak=%.4f\n",
              libraryState, loadedProgram, noteLast, noteTrigger, peak);
  check(libraryState >= 1.0f, "library state");
  check(peak > 0.001f, "instrument produces audio");

  // Default must be the blue bass.
  check(params[suite::P_PROGRAM] < 0.5f, "defaults to blue bass");

  desc->deactivate(handle);
  desc->run(handle, 512);
  desc->cleanup(handle);
  dlclose(lib);
  std::printf("suite_bass_lv2_host: %s\n", gFailures ? "FAILED" : "ok");
  return gFailures == 0 ? 0 : 1;
}
