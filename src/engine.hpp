// Suite Bass — engine.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Thin real-time wrapper around libsfizz.  Program loads happen on a worker
// thread into a fresh synth, then swap in between audio blocks; the audio
// thread never parses or streams a 1 GB library.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include <sfizz.h>

#include "library.hpp"
#include "params.hpp"

namespace suite {

class Engine {
public:
  Engine() = default;
  ~Engine() { shutdown(); }

  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  void prepare(double sampleRate, int maxBlock) {
    shutdown();
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock_ = std::min(std::max(maxBlock, 64), 4096);
    libraryDir_ = findLibraryDir();
    {
      std::lock_guard<std::mutex> lock(loadMutex_);
      quitting_ = false;
      requestedProgram_ = -1;
      requestedWarm_ = false;
      requested_ = false;
      requestedKey_ = -1;
      loadedProgram_ = -1;
      loadedWarm_ = false;
      loadedIsBlack_ = false;
    }
    shared_->libraryState.store(libraryDir_.empty() ? 3 : 1,
                               std::memory_order_relaxed);
    loader_ = std::thread([this] { loaderLoop(); });
  }

  void shutdown() {
    {
      std::lock_guard<std::mutex> lock(loadMutex_);
      quitting_ = true;
    }
    loadCv_.notify_all();
    if (loader_.joinable()) {
      loader_.join();
    }
    std::lock_guard<std::mutex> lock(synthMutex_);
    if (synth_) {
      sfizz_free(synth_);
      synth_ = nullptr;
    }
  }

  void setShared(Shared* shared) { shared_ = shared; }

  // Audio thread: send any changed parameters, then render.
  void process(float* left, float* right, int frames) {
    if (shared_) {
      const Params p = paramsFrom(*shared_);
      setParams(p);
    }
    float* channels[2] = {left, right};
    std::lock_guard<std::mutex> lock(synthMutex_);
    if (!synth_) {
      std::fill(left, left + frames, 0.0f);
      std::fill(right, right + frames, 0.0f);
      if (shared_) {
        shared_->outPeak.store(0.0f, std::memory_order_relaxed);
      }
      return;
    }
    int done = 0;
    while (done < frames) {
      const int n = std::min(frames - done, 2048);
      float* c[2] = {left + done, right + done};
      sfizz_render_block(synth_, c, 2, n);
      done += n;
    }
    const float gain = outputGain(params_.output);
    if (!gainInit_) {
      lastGain_ = gain;
      gainInit_ = true;
    }
    const float step = (gain - lastGain_) / std::max(1, frames);
    float g = lastGain_;
    float peak = 0.0f;
    for (int i = 0; i < frames; ++i) {
      g += step;
      left[i] *= g;
      right[i] *= g;
      peak = std::max(peak, std::max(std::fabs(left[i]), std::fabs(right[i])));
    }
    lastGain_ = gain;
    if (shared_) {
      shared_->outPeak.store(peak, std::memory_order_relaxed);
    }
  }

  void noteOn(int note, int velocity) {
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      if (synth_) {
        // The library's playable range is one octave above standard bass
        // MIDI notes (its low B sample is key 35 and sounds B0).
        sfizz_send_note_on(synth_, 0, note + 12, velocity);
      }
    }
    if (!shared_) {
      return;
    }
    const bool playable =
        params_.program == 0 ? (note >= 16 && note <= 63)
                             : (note >= 23 && note <= 64);
    if (playable) {
      shared_->noteOnUi(note, velocity);
    }
  }

  void noteOff(int note, int velocity) {
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      if (synth_) {
        sfizz_send_note_off(synth_, 0, note + 12, velocity);
      }
    }
    if (shared_ && note >= 16 && note <= 64) {
      shared_->noteOffUi(note);
    }
  }

  void allNotesOff() {
    std::lock_guard<std::mutex> lock(synthMutex_);
    if (synth_) {
      sfizz_all_sound_off(synth_);
    }
    if (shared_) {
      shared_->allNotesOffUi();
    }
  }

  // Safe from the host/UI thread: only asks the loader for a program.
  void requestProgram(int program, bool warm) {
    {
      std::lock_guard<std::mutex> lock(loadMutex_);
      requestedProgram_ = program;
      requestedWarm_ = warm;
      requested_ = true;
    }
    loadCv_.notify_one();
  }

private:
  static const char* programFile(int program, bool warm) {
    if (program == 0) {
      return warm ? "04-babyblue_warm.sfz" : "03-babyblue_all.sfz";
    }
    return warm ? "02-darkblack_keysw_warm.sfz" : "01-darkblack_keysw.sfz";
  }

  void loaderLoop() {
    for (;;) {
      int program = 0;
      bool warm = false;
      {
        std::unique_lock<std::mutex> lock(loadMutex_);
        loadCv_.wait(lock, [this] { return quitting_ || requested_; });
        if (quitting_) {
          return;
        }
        program = requestedProgram_;
        warm = requestedWarm_;
        requested_ = false;
      }
      loadProgram(program, warm);
    }
  }

  void loadProgram(int program, bool warm) {
    if (libraryDir_.empty()) {
      if (shared_) {
        shared_->libraryState.store(3, std::memory_order_relaxed);
      }
      return;
    }
    Params p;
    if (shared_) {
      p = paramsFrom(*shared_);
    }
    const std::string path = libraryDir_ + "/Programs/" +
                             programFile(program, warm);
    if (shared_) {
      shared_->libraryState.store(1, std::memory_order_relaxed);
    }
    sfizz_synth_t* fresh = sfizz_create_synth();
    if (!fresh) {
      return;
    }
    sfizz_set_sample_rate(fresh, static_cast<float>(sampleRate_));
    sfizz_set_samples_per_block(fresh, 2048);
    sfizz_set_volume(fresh, 6.0f);
    if (!sfizz_load_file(fresh, path.c_str())) {
      sfizz_free(fresh);
      if (shared_) {
        shared_->libraryState.store(3, std::memory_order_relaxed);
      }
      return;
    }
    sfizz_synth_t* old = nullptr;
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      sendAllControls(fresh, p, program);
      old = synth_;
      synth_ = fresh;
      loadedProgram_ = program;
      loadedWarm_ = warm;
      loadedIsBlack_ = program == 1;
      lastKeyswitch_ = -1;
      if (program == 1) {
        const int key = 31 - p.artic;
        sfizz_send_note_on(fresh, 0, key, 100);
        lastKeyswitch_ = key;
      }
    }
    if (old) {
      sfizz_free(old);
    }
    if (shared_) {
      shared_->libraryState.store(2, std::memory_order_relaxed);
      shared_->loadedProgram.store(program * 2 + (warm ? 1 : 0),
                                   std::memory_order_relaxed);
    }
  }

  void sendAllControls(sfizz_synth_t* s, const Params& p, int program) {
    sfizz_send_cc(s, 0, 24, ccOf(p.swell));
    sfizz_send_cc(s, 0, 25, ccOf(p.preroll));
    sfizz_send_cc(s, 0, 117, ccOf(p.humanize));
    sfizz_send_cc(s, 0, 107, ccOf(p.release));
    sfizz_send_cc(s, 0, 90, ccOf(p.cutoff));
    sfizz_send_cc(s, 0, 91, ccOf(p.resonance));
    sfizz_send_cc(s, 0, 92, ccOf(p.veltrack));
    sfizz_send_cc(s, 0, 93, ccOf(p.fenv));
    sfizz_send_cc(s, 0, 94, ccOf(p.fattack));
    sfizz_send_cc(s, 0, 95, ccOf(p.fdecay));
    sfizz_send_cc(s, 0, 113, ccOf(p.wobble));
    sfizz_send_cc(s, 0, 21, ccOf(p.vibDepth));
    sfizz_send_cc(s, 0, 112, ccOf(p.vibSpeed));
    sfizz_send_cc(s, 0, 115, ccOf(p.vibDelay));
    sfizz_send_cc(s, 0, 116, ccOf(p.vibFade));
    sfizz_send_cc(s, 0, 114, ccOf(p.tremolo));
    sfizz_send_cc(s, 0, 100, ccOf(p.unison));
    sfizz_send_cc(s, 0, 101, ccOf(p.width));
    sfizz_send_cc(s, 0, 105, p.mono ? 127 : 0);
    sfizz_send_cc(s, 0, 23, program == 0 && p.lowStr ? 0 : 127);
    cc_[21] = ccOf(p.vibDepth);
    cc_[23] = program == 0 && p.lowStr ? 0 : 127;
    cc_[24] = ccOf(p.swell);
    cc_[25] = ccOf(p.preroll);
    cc_[90] = ccOf(p.cutoff);
    cc_[91] = ccOf(p.resonance);
    cc_[92] = ccOf(p.veltrack);
    cc_[93] = ccOf(p.fenv);
    cc_[94] = ccOf(p.fattack);
    cc_[95] = ccOf(p.fdecay);
    cc_[100] = ccOf(p.unison);
    cc_[101] = ccOf(p.width);
    cc_[105] = p.mono ? 127 : 0;
    cc_[107] = ccOf(p.release);
    cc_[112] = ccOf(p.vibSpeed);
    cc_[113] = ccOf(p.wobble);
    cc_[114] = ccOf(p.tremolo);
    cc_[115] = ccOf(p.vibDelay);
    cc_[116] = ccOf(p.vibFade);
    cc_[117] = ccOf(p.humanize);
    ccValid_ = true;
  }

  void setParams(const Params& p) {
    // Program changes are handled by the loader thread.
    const int want = p.program * 2 + (p.warm ? 1 : 0);
    {
      std::lock_guard<std::mutex> lock(loadMutex_);
      if (want != requestedKey_) {
        requestedKey_ = want;
        requestedProgram_ = p.program;
        requestedWarm_ = p.warm;
        requested_ = true;
        loadCv_.notify_one();
      }
    }
    std::lock_guard<std::mutex> lock(synthMutex_);
    if (!synth_) {
      params_ = p;
      return;
    }
    auto send = [&](int cc, int v) {
      if (!ccValid_ || cc_[cc] != v) {
        sfizz_send_cc(synth_, 0, cc, v);
        cc_[cc] = v;
      }
    };
    send(24, ccOf(p.swell));
    send(25, ccOf(p.preroll));
    send(117, ccOf(p.humanize));
    send(107, ccOf(p.release));
    send(90, ccOf(p.cutoff));
    send(91, ccOf(p.resonance));
    send(92, ccOf(p.veltrack));
    send(93, ccOf(p.fenv));
    send(94, ccOf(p.fattack));
    send(95, ccOf(p.fdecay));
    send(113, ccOf(p.wobble));
    send(21, ccOf(p.vibDepth));
    send(112, ccOf(p.vibSpeed));
    send(115, ccOf(p.vibDelay));
    send(116, ccOf(p.vibFade));
    send(114, ccOf(p.tremolo));
    send(100, ccOf(p.unison));
    send(101, ccOf(p.width));
    send(105, p.mono ? 127 : 0);
    send(23, p.program == 0 && p.lowStr ? 0 : 127);
    if (loadedIsBlack_ && lastKeyswitch_ != 31 - p.artic) {
      if (lastKeyswitch_ >= 0) {
        sfizz_send_note_off(synth_, 0, lastKeyswitch_, 0);
      }
      lastKeyswitch_ = 31 - p.artic;
      sfizz_send_note_on(synth_, 0, lastKeyswitch_, 100);
    }
    params_ = p;
  }

  Shared* shared_ = nullptr;
  double sampleRate_ = 48000.0;
  int maxBlock_ = 2048;
  std::string libraryDir_;
  Params params_{};
  float lastGain_ = 1.0f;
  bool gainInit_ = false;

  sfizz_synth_t* synth_ = nullptr;  // guarded by synthMutex_
  std::mutex synthMutex_;
  int cc_[128] = {};
  bool ccValid_ = false;
  int lastKeyswitch_ = -1;

  std::thread loader_;
  std::mutex loadMutex_;
  std::condition_variable loadCv_;
  bool quitting_ = false;
  bool requested_ = false;
  int requestedProgram_ = -1;
  bool requestedWarm_ = false;
  int loadedProgram_ = -1;
  bool loadedWarm_ = false;
  bool loadedIsBlack_ = false;
  int requestedKey_ = -1;
};

} // namespace suite
