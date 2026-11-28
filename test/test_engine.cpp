#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "engine.hpp"

int main() {
  suite::Shared shared;
  suite::Engine engine;
  engine.setShared(&shared);
  engine.setPrefetchEnabled(false);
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
  // Re-requesting the same program must hit the synth cache.
  const auto beforeHits = engine.cacheHits();
  engine.requestProgram(0, false);
  for (int i = 0; i < 80 && engine.cacheHits() == beforeHits; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  std::printf("cache hits: %llu\n",
              static_cast<unsigned long long>(engine.cacheHits()));
  if (engine.cacheHits() == beforeHits) {
    return 3;
  }

  engine.noteOn(35, 110);
  std::vector<float> l(512), r(512);
  float peak = 0;
  for (int b = 0; b < 100; ++b) {
    engine.process(l.data(), r.data(), 512);
    for (float x : l) peak = std::max(peak, std::fabs(x));
  }
  std::printf("peak=%.5f outPeak=%.5f\n", peak, shared.outPeak.load());

  // Exercise the legato paths: slide and hammer/pull must render without
  // producing invalid samples. Audio quality is checked by ear.
  engine.noteOff(35, 0);
  for (int i = 0; i < 8; ++i) {
    engine.process(l.data(), r.data(), 512);
  }
  engine.setLegatoMode(1);
  engine.noteOn(40, 100);
  for (int i = 0; i < 8; ++i) {
    engine.process(l.data(), r.data(), 512);
  }
  engine.noteOn(42, 90);
  for (int i = 0; i < 24; ++i) {
    engine.process(l.data(), r.data(), 512);
    for (float x : l) {
      if (!std::isfinite(x)) {
        std::printf("slide produced non-finite output\n");
        return 4;
      }
      peak = std::max(peak, std::fabs(x));
    }
  }
  engine.setLegatoMode(2);
  engine.noteOn(43, 90);
  for (int i = 0; i < 24; ++i) {
    engine.process(l.data(), r.data(), 512);
    for (float x : l) {
      if (!std::isfinite(x)) {
        std::printf("hammer produced non-finite output\n");
        return 4;
      }
      peak = std::max(peak, std::fabs(x));
    }
  }
  engine.setLegatoMode(0);
  engine.noteOff(43, 0);
  std::printf("legato paths rendered, peak=%.5f\n", peak);

  // Alt-pick: repeated same notes should alternate velocity.
  engine.allNotesOff();
  shared.set(suite::P_ALT_PICK, 2);  // 1/16
  engine.setTempo(120.0);
  engine.process(l.data(), r.data(), 512);
  engine.noteOn(35, 100);
  engine.process(l.data(), r.data(), 512);
  const uint32_t alt1 = shared.noteVelocity(35);
  engine.noteOff(35, 0);
  for (int i = 0; i < 4; ++i) {
    engine.process(l.data(), r.data(), 512);
  }
  engine.noteOn(35, 100);
  engine.process(l.data(), r.data(), 512);
  const uint32_t alt2 = shared.noteVelocity(35);
  engine.noteOff(35, 0);
  for (int i = 0; i < 4; ++i) {
    engine.process(l.data(), r.data(), 512);
  }
  engine.noteOn(35, 100);
  engine.process(l.data(), r.data(), 512);
  const uint32_t alt3 = shared.noteVelocity(35);
  engine.noteOff(35, 0);
  std::printf("alt-pick velocities: %u %u %u\n", alt1, alt2, alt3);
  if (!(alt1 == 100 && alt2 < alt1 && alt3 == 100)) {
    std::printf("alt-pick velocity alternation failed\n");
    return 5;
  }

  return peak > 0.001f ? 0 : 2;
}
