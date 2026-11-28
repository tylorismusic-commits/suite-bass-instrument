// Suite Bass — host keyswitch mapping
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace suite {

// Host-facing keyswitch notes. The library's own keyswitches live at 27-31,
// but the playable samples are one octave above the host notes, so the library
// key range overlaps playable notes. We reserve 12-16 for the host and remap
// them to the library's 27-31 internally.
constexpr int kKeyswitchFirst = 12;
constexpr int kKeyswitchLast = 16;
constexpr int kKeyswitchCount = 5;

// Legato/expression mode keys, deliberately below the articulation bank so
// ordinary playing and the black-bass articulations are untouched.
constexpr int kLegatoKeyFirst = 8;
constexpr int kLegatoKeyLast = 11;
constexpr int kLegatoKeyCount = 4;
constexpr int kNormalKey = 12;

struct KeyswitchInfo {
  int note;       // host MIDI note
  int artic;      // P_ARTIC value
  int libraryKey; // SFZ keyswitch note
  const char* name;
};

constexpr KeyswitchInfo kKeyswitches[kKeyswitchCount] = {
    {12, 0, 31, "Pluck"},
    {13, 1, 30, "Ghost"},
    {14, 2, 29, "Staccato"},
    {15, 3, 28, "Behind the bridge"},
    {16, 4, 27, "Behind the bridge open"},
};

constexpr bool isKeyswitch(int key) {
  return key >= kKeyswitchFirst && key <= kKeyswitchLast;
}

constexpr bool isLegatoKeyswitch(int key) {
  return key >= kLegatoKeyFirst && key <= kLegatoKeyLast;
}

constexpr int legatoFromKeyswitch(int key) {
  return key - kLegatoKeyFirst;
}

// Labels exposed through clap.note-name. Includes the legato bank, the black
// articulation bank and the shared blue/black normal key.
constexpr int kNoteNameCount = 9;
constexpr int kNoteNameKeys[kNoteNameCount] = {8, 9, 10, 11, 12, 13, 14, 15, 16};
constexpr const char* kNoteNameNames[kNoteNameCount] = {
    "Legato Off", "Slide", "Hammer/Pull", "Auto",
    "Pluck / Normal", "Ghost", "Staccato", "Behind the bridge",
    "Behind the bridge open"};

constexpr int articFromKeyswitch(int key) {
  return key - kKeyswitchFirst;
}

constexpr int libraryKeyswitch(int artic) {
  return 31 - artic;
}

} // namespace suite
