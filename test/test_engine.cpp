#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "engine.hpp"

int main() {
  suite::Shared shared;
  suite::Engine engine;
  engine.setShared(&shared);
  engine.prepare(48000.0, 512);
  engine.requestProgram(0, false);
  std::printf("library dir found: %d\n", !suite::findLibraryDir().empty());
  for (int i = 0; i < 80; ++i) {
    if (shared.libraryState.load() >= 2) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  std::printf("state=%d loaded=%d\n", shared.libraryState.load(),
              shared.loadedProgram.load());
  if (shared.libraryState.load() == 3) {
    std::printf("PATH: %s\n", suite::findLibraryDir().c_str());
  }
  engine.noteOn(35, 110);
  std::vector<float> l(512), r(512);
  float peak = 0;
  for (int b = 0; b < 100; ++b) {
    engine.process(l.data(), r.data(), 512);
    for (float x : l) peak = std::max(peak, std::fabs(x));
  }
  std::printf("peak=%.5f outPeak=%.5f\n", peak, shared.outPeak.load());
  return peak > 0.001f ? 0 : 2;
}
