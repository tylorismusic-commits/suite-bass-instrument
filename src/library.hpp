// Suite Bass — library.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>

namespace suite {

// Returns the Black And Blue Basses root (the folder containing Programs/).
// The environment variable wins, then the documented per-user location.
inline std::string findLibraryDir() {
  namespace fs = std::filesystem;
  std::string candidates[6];
  int n = 0;
  if (const char* env = std::getenv("SUITE_BASS_LIBRARY")) {
    candidates[n++] = env;
  }
  if (const char* home = std::getenv("HOME")) {
    candidates[n++] = std::string(home) +
                      "/.local/share/suite-bass-instrument/"
                      "Black_And_Blue_Basses";
    candidates[n++] = std::string(home) + "/.local/share/Black_And_Blue_Basses";
    candidates[n++] = std::string(home) + "/Documents/Black_And_Blue_Basses";
  }
  candidates[n++] = "/usr/share/suite-bass-instrument/Black_And_Blue_Basses";
  for (int i = 0; i < n; ++i) {
    std::error_code ec;
    if (fs::exists(candidates[i] + "/Programs/03-babyblue_all.sfz", ec)) {
      return candidates[i];
    }
  }
  return {};
}

} // namespace suite
