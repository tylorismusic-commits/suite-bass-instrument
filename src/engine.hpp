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

#include "keyswitch.hpp"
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
    cacheHits_.store(0, std::memory_order_relaxed);
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      resetVoicesLocked();
      hostBend_ = 0.0f;
      sampleTime_ = 0;
      legatoMode_.store(0, std::memory_order_relaxed);
    }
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
    synth_ = nullptr;
    for (CacheEntry& entry : cache_) {
      if (entry.synth) {
        sfizz_free(entry.synth);
        entry.synth = nullptr;
      }
      entry.program = -1;
      entry.warm = false;
      entry.age = 0;
    }
  }

  void setShared(Shared* shared) { shared_ = shared; }

  void setPrefetchEnabled(bool enabled) { prefetchEnabled_ = enabled; }

  uint64_t cacheHits() const {
    return cacheHits_.load(std::memory_order_relaxed);
  }

  // Audio thread: send any changed parameters, then render.
  void process(float* left, float* right, int frames) {
    if (shared_) {
      const Params p = paramsFrom(*shared_);
      setParams(p);
    }
    std::lock_guard<std::mutex> lock(synthMutex_);
    if (!synth_) {
      std::fill(left, left + frames, 0.0f);
      std::fill(right, right + frames, 0.0f);
      if (shared_) {
        shared_->outPeak.store(0.0f, std::memory_order_relaxed);
      }
      return;
    }
    updateLegatoLocked(frames);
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
    sampleTime_ += frames;
  }

  void noteOn(int note, int velocity) {
    if (note < 0 || note > 127) {
      return;
    }
    int released = -1;
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      if (synth_) {
        int effectiveVelocity = velocity;
        const int altMode = params_.altPick;
        if (altMode > 0) {
          const double bpm = tempo_.load(std::memory_order_relaxed);
          const double division =
              altMode == 1 ? 0.5 : (altMode == 2 ? 0.25 : 0.125);
          const double noteSeconds = (60.0 / std::max(20.0, bpm)) * division;
          const uint64_t window =
              static_cast<uint64_t>(noteSeconds * 1.15 * sampleRate_);
          if (lastAltNote_ == note &&
              sampleTime_ - lastAltTime_ <= window) {
            altLow_ = !altLow_;
            if (altLow_) {
              effectiveVelocity = std::max(
                  1, static_cast<int>(effectiveVelocity * 0.82f));
            }
          } else {
            altLow_ = false;
          }
          lastAltNote_ = note;
          lastAltTime_ = sampleTime_;
        } else {
          lastAltNote_ = -1;
          altLow_ = false;
        }

        const int mode = legatoMode_.load(std::memory_order_relaxed);
        const bool prev =
            lastNote_ >= 0 && sampleTime_ > lastNoteOnTime_ &&
            (isActive(lastNote_) ||
             (sampleTime_ - lastNoteOffTime_) < legatoWindowSamples());
        const int interval = prev ? note - lastNote_ : 0;
        const int absInterval = std::abs(interval);
        bool handled = false;
        if (mode != 0 && prev && note != lastNote_) {
          if (mode == 1 && absInterval <= 2) {
            released = lastNote_;
            startSlideLocked(lastNote_, note, effectiveVelocity);
            handled = true;
          } else if (mode == 2 && absInterval <= 7) {
            released = lastNote_;
            startHammerLocked(lastNote_, note, effectiveVelocity);
            handled = true;
          } else if (mode == 3) {
            if (absInterval == 2) {
              released = lastNote_;
              startSlideLocked(lastNote_, note, effectiveVelocity);
              handled = true;
            } else if (absInterval == 1) {
              released = lastNote_;
              startHammerLocked(lastNote_, note, effectiveVelocity);
              handled = true;
            }
          }
        }
        if (!handled) {
          // A normal note must not inherit a pitch glide or attack fade from
          // a previous legato gesture.
          if (slideActive_) {
            slideActive_ = false;
            slideBend_ = 0.0f;
            sendPitchLocked();
          }
          restoreSwellLocked();
          sfizz_send_note_on(synth_, 0, note + 12, effectiveVelocity);
          setActive(note, true);
          lastNote_ = note;
          lastNoteOffTime_ = 0;
          lastNoteOnTime_ = sampleTime_;
        }
        // The UI dot follows the velocity actually sent to the sampler.
        velocity = effectiveVelocity;
      }
    }
    if (!shared_) {
      return;
    }
    if (released >= 16 && released <= 64) {
      shared_->noteOffUi(released);
    }
    const bool playable =
        params_.program == 0 ? (note >= 16 && note <= 63)
                             : (note >= 23 && note <= 64);
    if (playable) {
      shared_->noteOnUi(note, velocity);
    }
  }

  void noteOff(int note, int velocity) {
    if (note < 0 || note > 127) {
      return;
    }
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      if (synth_) {
        sfizz_send_note_off(synth_, 0, note + 12, velocity);
      }
      setActive(note, false);
      if (note == lastNote_) {
        lastNoteOffTime_ = sampleTime_;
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
      restoreSwellLocked();
    }
    activeLow_ = 0;
    activeHigh_ = 0;
    lastNote_ = -1;
    lastNoteOffTime_ = 0;
    lastNoteOnTime_ = 0;
    slideActive_ = false;
    slideBend_ = 0.0f;
    lastAltNote_ = -1;
    altLow_ = false;
    if (synth_) {
      sendPitchLocked();
    }
    if (shared_) {
      shared_->allNotesOffUi();
    }
  }

  void setLegatoMode(int mode) {
    legatoMode_.store(std::clamp(mode, 0, 3), std::memory_order_relaxed);
  }

  int legatoMode() const {
    return legatoMode_.load(std::memory_order_relaxed);
  }

  // Host pitch wheel, normalized -1..1. Applied to the whole synth channel.
  void pitchBend(float normalized) {
    std::lock_guard<std::mutex> lock(synthMutex_);
    hostBend_ = std::clamp(normalized, -1.0f, 1.0f);
    sendPitchLocked();
  }

  void setTempo(double bpm) {
    if (std::isfinite(bpm) && bpm > 1.0) {
      tempo_.store(std::clamp(bpm, 20.0, 300.0), std::memory_order_relaxed);
    }
  }

  // Safe from the host/UI thread: only asks the loader for a program.
  void requestProgram(int program, bool warm) {
    if (shared_ && !libraryDir_.empty()) {
      shared_->libraryState.store(1, std::memory_order_relaxed);
    }
    {
      std::lock_guard<std::mutex> lock(loadMutex_);
      requestedProgram_ = program;
      requestedWarm_ = warm;
      requested_ = true;
    }
    loadCv_.notify_one();
  }

private:
  static uint64_t noteBit(int note) {
    return 1ull << (note & 63);
  }

  bool isActive(int note) const {
    return note < 64 ? (activeLow_ & noteBit(note)) != 0
                     : (activeHigh_ & noteBit(note)) != 0;
  }

  void setActive(int note, bool on) {
    uint64_t& bits = note < 64 ? activeLow_ : activeHigh_;
    if (on) {
      bits |= noteBit(note);
    } else {
      bits &= ~noteBit(note);
    }
  }

  uint64_t legatoWindowSamples() const {
    return static_cast<uint64_t>(sampleRate_ * 0.08);
  }

  void sendPitchLocked() {
    if (!synth_) {
      return;
    }
    const float pitch = std::clamp(hostBend_ + slideBend_, -1.0f, 1.0f);
    sfizz_send_hd_pitch_wheel(synth_, 0, pitch);
  }

  void restoreSwellLocked() {
    if (!synth_ || legatoFadeRemaining_ <= 0.0f) {
      return;
    }
    legatoFadeRemaining_ = 0.0f;
    const int swell = ccOf(params_.swell);
    sfizz_send_cc(synth_, 0, 24, swell);
    cc_[24] = swell;
  }

  void startSlideLocked(int previous, int note, int velocity) {
    const int interval = note - previous;
    restoreSwellLocked();
    sfizz_send_note_off(synth_, 0, previous + 12, 0);
    setActive(previous, false);
    slideFrom_ = std::clamp(static_cast<float>(-interval) / 2.0f, -1.0f, 1.0f);
    slideTo_ = 0.0f;
    slideBend_ = slideFrom_;
    slideElapsed_ = 0.0f;
    slideDuration_ = 0.12f;
    slideActive_ = true;
    sendPitchLocked();
    sfizz_send_note_on(synth_, 0, note + 12, velocity);
    setActive(note, true);
    lastNote_ = note;
    lastNoteOffTime_ = 0;
    lastNoteOnTime_ = sampleTime_;
  }

  void startHammerLocked(int previous, int note, int velocity) {
    restoreSwellLocked();
    sfizz_send_note_off(synth_, 0, previous + 12, 0);
    setActive(previous, false);
    slideActive_ = false;
    slideBend_ = 0.0f;
    sendPitchLocked();
    // The library maps CC24 to attack time. A brief low value gives the new
    // note a short fade-in, softening the pick attack without the extreme
    // Ghost mute. It is restored to the user's Swell after the attack.
    constexpr int kLegatoAttackCC = 5;
    sfizz_send_cc(synth_, 0, 24, kLegatoAttackCC);
    cc_[24] = kLegatoAttackCC;
    legatoFadeRemaining_ = 0.050f;
    const int vel = std::max(1, static_cast<int>(velocity * 0.82f));
    sfizz_send_note_on(synth_, 0, note + 12, vel);
    setActive(note, true);
    lastNote_ = note;
    lastNoteOffTime_ = 0;
    lastNoteOnTime_ = sampleTime_;
  }

  void updateLegatoLocked(int frames) {
    if (!synth_) {
      return;
    }
    const float dt = static_cast<float>(frames) / static_cast<float>(sampleRate_);
    if (slideActive_) {
      slideElapsed_ += dt;
      const float t = std::clamp(slideElapsed_ / slideDuration_, 0.0f, 1.0f);
      const float eased = t * t * (3.0f - 2.0f * t);
      slideBend_ = slideFrom_ + (slideTo_ - slideFrom_) * eased;
      if (t >= 1.0f) {
        slideActive_ = false;
        slideBend_ = slideTo_;
      }
      sendPitchLocked();
    }
    if (legatoFadeRemaining_ > 0.0f) {
      legatoFadeRemaining_ -= dt;
      if (legatoFadeRemaining_ <= 0.0f) {
        legatoFadeRemaining_ = 0.0f;
        const int swell = ccOf(params_.swell);
        sfizz_send_cc(synth_, 0, 24, swell);
        cc_[24] = swell;
      }
    }
  }

  void resetVoicesLocked() {
    activeLow_ = 0;
    activeHigh_ = 0;
    lastNote_ = -1;
    lastNoteOffTime_ = 0;
    lastNoteOnTime_ = 0;
    slideActive_ = false;
    slideBend_ = 0.0f;
    legatoFadeRemaining_ = 0.0f;
    lastAltNote_ = -1;
    lastAltTime_ = 0;
    altLow_ = false;
  }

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
      bool quit = false;
      bool pending = false;
      {
        std::lock_guard<std::mutex> lock(loadMutex_);
        quit = quitting_;
        pending = requested_;
      }
      if (!quit && !pending) {
        prefetchOther(program, warm);
      }
    }
  }

  bool cacheContains(int program, bool warm) const {
    for (const CacheEntry& entry : cache_) {
      if (entry.synth && entry.program == program && entry.warm == warm) {
        return true;
      }
    }
    return false;
  }

  // Load the other bass into the cache without making it current. This makes
  // the first blue <-> black switch fast once the current program is ready.
  void prefetchOther(int program, bool warm) {
    if (!prefetchEnabled_ || libraryDir_.empty()) {
      return;
    }
    const int other = program ^ 1;
    if (cacheContains(other, warm)) {
      return;
    }
    int slot = -1;
    for (int i = 0; i < kCacheSize; ++i) {
      if (!cache_[i].synth) {
        slot = i;
        break;
      }
    }
    if (slot < 0) {
      return;
    }
    const std::string path = libraryDir_ + "/Programs/" +
                             programFile(other, warm);
    sfizz_synth_t* fresh = sfizz_create_synth();
    if (!fresh) {
      return;
    }
    sfizz_set_sample_rate(fresh, static_cast<float>(sampleRate_));
    sfizz_set_samples_per_block(fresh, 2048);
    sfizz_set_volume(fresh, 6.0f);
    if (!sfizz_load_file(fresh, path.c_str())) {
      sfizz_free(fresh);
      return;
    }
    cache_[slot].program = other;
    cache_[slot].warm = warm;
    cache_[slot].synth = fresh;
    cache_[slot].age = 0;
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

    // Hot-swap a previously loaded program. Keeping the last two synths alive
    // makes blue <-> black switching effectively instant after the first load.
    for (int i = 0; i < kCacheSize; ++i) {
      if (!cache_[i].synth || cache_[i].program != program ||
          cache_[i].warm != warm) {
        continue;
      }
      sfizz_synth_t* cached = cache_[i].synth;
      {
        std::lock_guard<std::mutex> lock(synthMutex_);
        sfizz_all_sound_off(cached);
        sendAllControls(cached, p, program);
        synth_ = cached;
        loadedProgram_ = program;
        loadedWarm_ = warm;
        loadedIsBlack_ = program == 1;
        lastKeyswitch_ = -1;
        if (program == 1) {
          const int key = libraryKeyswitch(p.artic);
          sfizz_send_note_on(cached, 0, key, 100);
          lastKeyswitch_ = key;
        }
        resetVoicesLocked();
        sendPitchLocked();
        cache_[i].age = ++cacheAge_;
      }
      cacheHits_.fetch_add(1, std::memory_order_relaxed);
      if (shared_) {
        shared_->allNotesOffUi();
        shared_->libraryState.store(2, std::memory_order_relaxed);
        shared_->loadedProgram.store(program * 2 + (warm ? 1 : 0),
                                     std::memory_order_relaxed);
      }
      return;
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

    sfizz_synth_t* evicted = nullptr;
    {
      std::lock_guard<std::mutex> lock(synthMutex_);
      sendAllControls(fresh, p, program);
      synth_ = fresh;
      loadedProgram_ = program;
      loadedWarm_ = warm;
      loadedIsBlack_ = program == 1;
      lastKeyswitch_ = -1;
      if (program == 1) {
        const int key = libraryKeyswitch(p.artic);
        sfizz_send_note_on(fresh, 0, key, 100);
        lastKeyswitch_ = key;
      }
      resetVoicesLocked();
      sendPitchLocked();
      int slot = -1;
      for (int i = 0; i < kCacheSize; ++i) {
        if (!cache_[i].synth) {
          slot = i;
          break;
        }
      }
      if (slot < 0) {
        slot = cache_[0].age <= cache_[1].age ? 0 : 1;
      }
      evicted = cache_[slot].synth;
      cache_[slot].program = program;
      cache_[slot].warm = warm;
      cache_[slot].synth = fresh;
      cache_[slot].age = ++cacheAge_;
    }
    if (evicted) {
      sfizz_free(evicted);
    }
    if (shared_) {
      shared_->allNotesOffUi();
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
    if (legatoFadeRemaining_ <= 0.0f) {
      send(24, ccOf(p.swell));
    }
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
    if (loadedIsBlack_ && lastKeyswitch_ != libraryKeyswitch(p.artic)) {
      if (lastKeyswitch_ >= 0) {
        sfizz_send_note_off(synth_, 0, lastKeyswitch_, 0);
      }
      lastKeyswitch_ = libraryKeyswitch(p.artic);
      sfizz_send_note_on(synth_, 0, lastKeyswitch_, 100);
    }
    legatoMode_.store(std::clamp(p.legato, 0, 3), std::memory_order_relaxed);
    if (p.altPick != params_.altPick) {
      lastAltNote_ = -1;
      altLow_ = false;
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

  static constexpr int kCacheSize = 2;
  struct CacheEntry {
    int program = -1;
    bool warm = false;
    sfizz_synth_t* synth = nullptr;
    uint64_t age = 0;
  };
  CacheEntry cache_[kCacheSize];
  uint64_t cacheAge_ = 0;
  std::atomic<uint64_t> cacheHits_{0};
  bool prefetchEnabled_ = true;

  sfizz_synth_t* synth_ = nullptr;  // guarded by synthMutex_
  std::mutex synthMutex_;
  int cc_[128] = {};
  bool ccValid_ = false;
  int lastKeyswitch_ = -1;

  std::atomic<int> legatoMode_{0};
  std::atomic<double> tempo_{120.0};
  float hostBend_ = 0.0f;
  float slideBend_ = 0.0f;
  float slideFrom_ = 0.0f;
  float slideTo_ = 0.0f;
  float slideElapsed_ = 0.0f;
  float slideDuration_ = 0.0f;
  bool slideActive_ = false;
  float legatoFadeRemaining_ = 0.0f;
  int lastNote_ = -1;
  uint64_t lastNoteOffTime_ = 0;
  uint64_t lastNoteOnTime_ = 0;
  uint64_t sampleTime_ = 0;
  int lastAltNote_ = -1;
  uint64_t lastAltTime_ = 0;
  bool altLow_ = false;
  uint64_t activeLow_ = 0;
  uint64_t activeHigh_ = 0;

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
