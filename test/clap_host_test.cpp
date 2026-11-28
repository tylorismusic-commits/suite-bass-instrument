// Suite Bass — minimal CLAP instrument host test
// SPDX-License-Identifier: GPL-3.0-or-later
#include <clap/all.h>
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "keyswitch.hpp"
#include "params.hpp"

namespace {

int gFailures = 0;

struct EventList {
  const clap_event_header_t* event = nullptr;
};

uint32_t eventSize(const clap_input_events_t* list) {
  return list->ctx && static_cast<EventList*>(list->ctx)->event ? 1 : 0;
}

const clap_event_header_t* eventGet(const clap_input_events_t* list,
                                    uint32_t index) {
  if (index != 0 || !list->ctx) {
    return nullptr;
  }
  return static_cast<EventList*>(list->ctx)->event;
}

bool outPush(const clap_output_events_t*, const clap_event_header_t*) {
  return true;
}

const clap_host_t kHost = [] {
  clap_host_t h{};
  h.clap_version = CLAP_VERSION;
  h.name = "suite-bass-test";
  h.vendor = "tylorismusic";
  h.url = "https://example.invalid";
  h.version = "0";
  return h;
}();

bool check(bool ok, const char* what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++gFailures;
  }
  return ok;
}

} // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "build/clap/SuiteBass.clap";
  void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!check(lib != nullptr, dlerror())) {
    return 1;
  }
  auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
  if (!check(entry != nullptr, "clap_entry")) return 1;
  if (!check(entry->init(path), "entry init")) return 1;
  const auto* factory = static_cast<const clap_plugin_factory_t*>(
      entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  if (!check(factory != nullptr, "factory")) return 1;
  const clap_plugin_descriptor_t* desc = factory->get_plugin_descriptor(factory, 0);
  if (!check(desc != nullptr, "descriptor")) return 1;
  std::printf("loaded: %s (%s)\n", desc->name, desc->id);

  const clap_plugin_t* plugin = factory->create_plugin(factory, &kHost, desc->id);
  if (!check(plugin != nullptr, "create_plugin")) return 1;
  if (!check(plugin->init(plugin), "plugin init")) return 1;

  const auto* params = static_cast<const clap_plugin_params_t*>(
      plugin->get_extension(plugin, CLAP_EXT_PARAMS));
  if (!check(params != nullptr, "params extension")) return 1;
  if (check(params->count(plugin) == static_cast<uint32_t>(suite::P_COUNT),
            "parameter count")) {
    std::printf("parameters: %u\n", params->count(plugin));
  }

  const auto* notes = static_cast<const clap_plugin_note_ports_t*>(
      plugin->get_extension(plugin, CLAP_EXT_NOTE_PORTS));
  if (check(notes != nullptr, "note ports")) {
    clap_note_port_info_t info{};
    if (check(notes->count(plugin, true) == 1, "one note input") &&
        check(notes->get(plugin, 0, true, &info), "note port info")) {
      check((info.supported_dialects & CLAP_NOTE_DIALECT_CLAP) != 0,
            "note input accepts CLAP notes");
      check((info.supported_dialects & CLAP_NOTE_DIALECT_MIDI) != 0,
            "note input accepts MIDI (pitch bend and CC)");
      check(info.preferred_dialect == CLAP_NOTE_DIALECT_MIDI,
            "note input prefers the MIDI dialect");
      std::printf("note input: %s (dialects 0x%x, preferred 0x%x)\n",
                  info.name, info.supported_dialects, info.preferred_dialect);
    }
  }

  const auto* noteNames = static_cast<const clap_plugin_note_name_t*>(
      plugin->get_extension(plugin, CLAP_EXT_NOTE_NAME));
  if (check(noteNames != nullptr, "note name extension")) {
    check(noteNames->count(plugin) ==
              static_cast<uint32_t>(suite::kNoteNameCount),
          "keyswitch note-name count");
    for (int i = 0; i < suite::kNoteNameCount; ++i) {
      clap_note_name_t nn{};
      if (check(noteNames->get(plugin, static_cast<uint32_t>(i), &nn),
                "keyswitch note-name get")) {
        check(nn.key == suite::kNoteNameKeys[i], "keyswitch note number");
        check(std::strcmp(nn.name, suite::kNoteNameNames[i]) == 0,
              "keyswitch note name");
        check(nn.port == -1 && nn.channel == -1,
              "keyswitch note applies to all ports/channels");
      }
    }
  }

  const auto* audio = static_cast<const clap_plugin_audio_ports_t*>(
      plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS));
  if (check(audio != nullptr, "audio ports")) {
    if (check(audio->count(plugin, false) == 1, "one stereo output")) {
      clap_audio_port_info_t info{};
      check(audio->get(plugin, 0, false, &info), "audio port info");
    }
    check(audio->count(plugin, true) == 0, "no audio input");
  }

  if (!check(plugin->activate(plugin, 48000.0, 0, 512), "activate")) return 1;
  plugin->start_processing(plugin);

  std::vector<float> l(512, 0.0f), r(512, 0.0f);
  float* outPtrs[2] = {l.data(), r.data()};
  clap_audio_buffer_t out{};
  out.data32 = outPtrs;
  out.channel_count = 2;
  clap_process_t proc{};
  proc.frames_count = 512;
  proc.audio_outputs = &out;
  proc.audio_outputs_count = 1;

  EventList eventList{};
  clap_input_events_t inEvents{};
  inEvents.ctx = &eventList;
  inEvents.size = eventSize;
  inEvents.get = eventGet;
  clap_output_events_t outEvents{};
  outEvents.try_push = outPush;
  proc.in_events = &inEvents;
  proc.out_events = &outEvents;

  clap_event_note_t note{};
  note.header.size = sizeof(note);
  note.header.time = 0;
  note.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  note.header.type = CLAP_EVENT_NOTE_ON;
  note.note_id = -1;
  note.port_index = 0;
  note.channel = 0;
  note.key = 23;
  note.velocity = 0.8;

  // The 1 GB library loads on a worker thread. Retrigger the note while it
  // finishes, and stop as soon as the instrument is audible.
  float peak = 0.0f;
  for (int block = 0; block < 3000; ++block) {
    usleep(4000);
    if ((block % 50) == 0) {
      eventList.event = &note.header;
    } else {
      eventList.event = nullptr;
    }
    check(plugin->process(plugin, &proc) == CLAP_PROCESS_CONTINUE, "process");
    for (int i = 0; i < 512; ++i) {
      if (!std::isfinite(l[i]) || !std::isfinite(r[i])) {
        check(false, "finite output");
        break;
      }
      peak = std::max(peak, std::fabs(l[i]));
      peak = std::max(peak, std::fabs(r[i]));
    }
    if (peak > 0.001f) {
      break;
    }
  }
  std::printf("note peak: %.4f\n", peak);
  check(peak > 0.001f, "instrument produces audio");

  note.header.type = CLAP_EVENT_NOTE_OFF;
  eventList.event = &note.header;
  plugin->process(plugin, &proc);
  eventList.event = nullptr;

  // The port prefers MIDI, so hosts deliver note on/off and pitch bend as raw
  // MIDI. Play through that path and sweep the wheel; a host that only saw the
  // CLAP dialect (the old bug) would never send the 0xE0 event at all.
  clap_event_midi_t midi{};
  midi.header.size = sizeof(midi);
  midi.header.time = 0;
  midi.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  midi.header.type = CLAP_EVENT_MIDI;
  midi.port_index = 0;

  midi.data[0] = 0x90;
  midi.data[1] = 35;
  midi.data[2] = 100;
  eventList.event = &midi.header;
  plugin->process(plugin, &proc);
  eventList.event = nullptr;

  float midiPeak = 0.0f;
  bool midiFinite = true;
  for (int block = 0; block < 64; ++block) {
    plugin->process(plugin, &proc);
    for (int i = 0; i < 512; ++i) {
      if (!std::isfinite(l[i]) || !std::isfinite(r[i])) {
        midiFinite = false;
      }
      midiPeak = std::max(midiPeak, std::fabs(l[i]));
    }
  }
  check(midiFinite, "MIDI note output is finite");
  check(midiPeak > 0.001f, "MIDI note produces audio");

  midi.data[0] = 0xE0;
  midi.data[1] = 0x7F;
  midi.data[2] = 0x7F; // maximum upward bend
  eventList.event = &midi.header;
  bool bendFinite = true;
  for (int block = 0; block < 8; ++block) {
    plugin->process(plugin, &proc);
    for (int i = 0; i < 512; ++i) {
      if (!std::isfinite(l[i]) || !std::isfinite(r[i])) {
        bendFinite = false;
      }
    }
  }
  check(bendFinite, "pitch bend output is finite");

  midi.data[1] = 0x00;
  midi.data[2] = 0x40; // return to centre
  plugin->process(plugin, &proc);

  midi.data[0] = 0x80;
  midi.data[1] = 35;
  midi.data[2] = 0;
  eventList.event = &midi.header;
  plugin->process(plugin, &proc);
  eventList.event = nullptr;

  // Select the black bass, then check that host keyswitch notes 12-16 update
  // the articulation without being played as notes.
  clap_event_param_value_t programEvent{};
  programEvent.header.size = sizeof(programEvent);
  programEvent.header.time = 0;
  programEvent.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  programEvent.header.type = CLAP_EVENT_PARAM_VALUE;
  programEvent.param_id = suite::P_PROGRAM;
  programEvent.note_id = -1;
  programEvent.port_index = -1;
  programEvent.channel = -1;
  programEvent.key = -1;
  programEvent.value = 1.0;
  eventList.event = &programEvent.header;
  plugin->process(plugin, &proc);
  eventList.event = nullptr;

  auto articValue = [&] {
    double v = -1.0;
    params->get_value(plugin, suite::P_ARTIC, &v);
    return v;
  };

  clap_event_note_t keyswitch = note;
  keyswitch.header.type = CLAP_EVENT_NOTE_ON;
  keyswitch.key = 16;
  keyswitch.velocity = 1.0;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(articValue() - 4.0) < 0.001, "keyswitch 16 = btb open");

  keyswitch.key = 12;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(articValue() - 0.0) < 0.001, "keyswitch 12 = pluck");

  keyswitch.header.type = CLAP_EVENT_NOTE_OFF;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(articValue() - 0.0) < 0.001,
        "keyswitch release does not change articulation");
  eventList.event = nullptr;

  auto paramValue = [&](uint32_t id) {
    double v = -1.0;
    params->get_value(plugin, id, &v);
    return v;
  };

  keyswitch.header.type = CLAP_EVENT_NOTE_ON;
  keyswitch.velocity = 1.0;
  keyswitch.key = 9;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(paramValue(suite::P_LEGATO) - 1.0) < 0.001,
        "legato keyswitch 9 = slide");

  keyswitch.key = 10;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(paramValue(suite::P_LEGATO) - 2.0) < 0.001,
        "legato keyswitch 10 = hammer/pull");

  keyswitch.key = 8;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(paramValue(suite::P_LEGATO) - 0.0) < 0.001,
        "legato keyswitch 8 = off");

  // Key 12 is the normal/pluck reset on both basses: it must clear the
  // legato mode as well as select Pluck on black.
  programEvent.value = 1.0;
  eventList.event = &programEvent.header;
  plugin->process(plugin, &proc);
  keyswitch.key = 10;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(paramValue(suite::P_LEGATO) - 2.0) < 0.001,
        "black legato armed before normal reset");
  keyswitch.key = 12;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(paramValue(suite::P_LEGATO) - 0.0) < 0.001,
        "black normal key turns legato off");
  check(std::fabs(paramValue(suite::P_ARTIC) - 0.0) < 0.001,
        "black normal key selects pluck");

  // Blue normal: key 12 resets legato and articulation too.
  keyswitch.key = 9;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  programEvent.value = 0.0;
  eventList.event = &programEvent.header;
  plugin->process(plugin, &proc);
  keyswitch.key = 12;
  eventList.event = &keyswitch.header;
  plugin->process(plugin, &proc);
  check(std::fabs(paramValue(suite::P_LEGATO) - 0.0) < 0.001,
        "blue normal key turns legato off");
  check(std::fabs(paramValue(suite::P_ARTIC) - 0.0) < 0.001,
        "blue normal key selects pluck");
  eventList.event = nullptr;

  // Exercise the editor under the host's X11 display.
  const auto* gui = static_cast<const clap_plugin_gui_t*>(
      plugin->get_extension(plugin, CLAP_EXT_GUI));
  if (gui && gui->is_api_supported &&
      gui->is_api_supported(plugin, CLAP_WINDOW_API_X11, false)) {
    uint32_t gw = 0, gh = 0;
    if (gui->get_size && gui->get_size(plugin, &gw, &gh)) {
      std::printf("gui size: %ux%u\n", gw, gh);
    }
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy) {
      const Window win = XCreateSimpleWindow(
          dpy, DefaultRootWindow(dpy), 0, 0, 1040, 640, 0, 0, 0);
      XMapWindow(dpy, win);
      XFlush(dpy);
      clap_window_t cw{};
      cw.api = CLAP_WINDOW_API_X11;
      cw.x11 = win;
      if (gui->create(plugin, CLAP_WINDOW_API_X11, false)) {
        if (gui->set_parent) {
          check(gui->set_parent(plugin, &cw), "gui set_parent");
        }
        gui->show(plugin);
        XFlush(dpy);
        usleep(300000);
        gui->hide(plugin);
        gui->destroy(plugin);
        std::printf("gui: opened\n");
      }
      XDestroyWindow(dpy, win);
      XCloseDisplay(dpy);
    }
  }

  plugin->stop_processing(plugin);
  plugin->deactivate(plugin);
  plugin->destroy(plugin);
  entry->deinit();
  dlclose(lib);
  std::printf("suite_bass_clap_host: %s\n", gFailures ? "FAILED" : "ok");
  return gFailures == 0 ? 0 : 1;
}
