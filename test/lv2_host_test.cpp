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
  UI_NOTE,
  UI_GATE,
  UI_ARTIC,
  UI_LEGATO,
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
  float uiNote = 0, uiGate = 0, uiArtic = 0, uiLegato = 0;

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
  desc->connect_port(handle, UI_NOTE, &uiNote);
  desc->connect_port(handle, UI_GATE, &uiGate);
  desc->connect_port(handle, UI_ARTIC, &uiArtic);
  desc->connect_port(handle, UI_LEGATO, &uiLegato);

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
      const uint8_t data[3] = {0x90, 23, 100};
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

  // The custom UI auditions notes by writing ui_note + ui_gate.  Verify that
  // the host-visible state follows those ports.  Clear the leftover MIDI
  // event from the smoke test first.
  lv2_atom_sequence_clear(seq);
  uiNote = 33.0f;
  uiGate = 1.0f;
  desc->run(handle, 512);
  check(noteLast >= 32.5f && noteLast <= 33.5f, "ui note on");
  check(noteGate > 0.5f, "ui note gate on");

  uiNote = 40.0f;
  desc->run(handle, 512);
  check(noteLast >= 39.5f && noteLast <= 40.5f, "ui note change");

  uiGate = 0.0f;
  desc->run(handle, 512);
  check(noteGate < 0.5f, "ui note gate off");

  // Host keyswitches 12-16 change the articulation without playing a note.
  auto appendRaw = [&](uint8_t a, uint8_t b, uint8_t c) {
    uint8_t eventBuffer[sizeof(LV2_Atom_Event) + 3] = {};
    auto* event = reinterpret_cast<LV2_Atom_Event*>(eventBuffer);
    event->time.frames = 0;
    event->body.size = 3;
    event->body.type = midiType;
    const uint8_t data[3] = {a, b, c};
    std::memcpy(eventBuffer + sizeof(LV2_Atom_Event), data, 3);
    lv2_atom_sequence_append_event(seq, sizeof(midiBuf) - sizeof(LV2_Atom),
                                   event);
  };
  auto appendNote = [&](uint8_t key) { appendRaw(0x90, key, 100); };
  lv2_atom_sequence_clear(seq);
  params[suite::P_PROGRAM] = 1.0f;
  desc->run(handle, 512);
  appendNote(16);
  desc->run(handle, 512);
  check(uiArtic > 3.5f && uiArtic < 4.5f, "keyswitch 16 = btb open");
  lv2_atom_sequence_clear(seq);
  appendNote(12);
  desc->run(handle, 512);
  check(uiArtic > -0.5f && uiArtic < 0.5f, "keyswitch 12 = pluck");
  check(params[suite::P_ARTIC] < 0.5f, "ui artic port follows keyswitch");
  lv2_atom_sequence_clear(seq);
  appendNote(9);
  desc->run(handle, 512);
  check(uiLegato > 0.5f && uiLegato < 1.5f, "legato keyswitch 9 = slide");
  lv2_atom_sequence_clear(seq);
  appendNote(8);
  desc->run(handle, 512);
  check(uiLegato > -0.5f && uiLegato < 0.5f, "legato keyswitch 8 = off");
  lv2_atom_sequence_clear(seq);
  appendNote(10);
  desc->run(handle, 512);
  check(uiLegato > 1.5f && uiLegato < 2.5f, "legato keyswitch 10 = hammer");
  lv2_atom_sequence_clear(seq);
  appendNote(12);
  desc->run(handle, 512);
  check(uiLegato > -0.5f && uiLegato < 0.5f,
        "normal keyswitch 12 resets legato");
  check(uiArtic > -0.5f && uiArtic < 0.5f,
        "normal keyswitch 12 selects pluck");

  // Raw MIDI pitch bend (0xE0) must reach the engine. The audible pitch shift
  // is covered by suite_engine; here we confirm the LV2 parser forwards it
  // without producing invalid samples.
  lv2_atom_sequence_clear(seq);
  appendRaw(0x90, 35, 100);
  desc->run(handle, 512);
  lv2_atom_sequence_clear(seq);
  appendRaw(0xE0, 0x7F, 0x7F); // maximum upward bend
  desc->run(handle, 512);
  bool bendFinite = true;
  for (int i = 0; i < 512; ++i) {
    if (!std::isfinite(outL[i]) || !std::isfinite(outR[i])) {
      bendFinite = false;
    }
  }
  check(bendFinite, "pitch bend output is finite");
  lv2_atom_sequence_clear(seq);
  appendRaw(0xE0, 0x00, 0x40); // return to centre
  desc->run(handle, 512);
  lv2_atom_sequence_clear(seq);
  appendRaw(0x80, 35, 0);
  desc->run(handle, 512);

  desc->deactivate(handle);
  desc->run(handle, 512);
  desc->cleanup(handle);
  dlclose(lib);
  std::printf("suite_bass_lv2_host: %s\n", gFailures ? "FAILED" : "ok");
  return gFailures == 0 ? 0 : 1;
}
