// MuseSound3DBox — common.h
// Shared types for the MuseSound3DBox VISE plugin (v0.1, untested).
// SPDX-License-Identifier: GPL-3.0-or-later
// Sources / credits (see ../PLAN.md §1):
//   - VISE SDK: vise/sdk/include/vise.h, vise.hpp (ABI 1.10 in this repo)
//   - vi_radio (c4k3ss, MIT): asi/src/beat.rs — WASAPI process-loopback
//     capture of Spotify, 7.1 front pair, V_LOW = 0.0001, gain x10000.
//   - GTA-6-Custom-Radio-Station (kunaiss, GPL-3.0): src/spotify_capture.cpp
//     (C++ port of the same capture; open_capture / media_mixer_volume),
//     src/spotify_parked_output.hpp (WinMM waveOut, 480-frame blocks),
//     src/spatial_dsp.hpp (spatial DSP per sample).
//   - TheBigRadVIo-Mod (SixEyedVixen, GPL-3.0, fork of LARP-SpotifyRadio):
//     src/spatial-radio/SpatialMix.h (spatialGain, (1-d/35)^2),
//     SpatialProcessor.h (low-pass + dry/wet + RMS levelling + limiter).
// This plugin does NOT hook the game wave player, does NOT clone a radio
// station and does NOT read game-memory addresses (unlike vi_radio
// inject.rs / setup.rs). Audio never passes through the cabin radio
// emitter: capture -> ring -> DSP -> WinMM waveOut, like the v0.3.0 MP3 engine
// does for folder MP3s. See PLAN.md §2.1.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace glsb {

// ---------------------------------------------------------------------------
// Config (loaded from MuseSound3DBox.ini next to the DLL; see config.cpp)
// ---------------------------------------------------------------------------
struct Config {
    float range_m = 35.0f;            // MaxDistance: gain is 0 at/after this.
    // v0.1.1: 8000 Hz, not TheBigRadVIo's 2300 Hz — that value models sound
    // escaping a CLOSED cabin through bodywork. A box in an open truck bed
    // plays in open air; 2300 Hz made the music muffled (video analysis
    // 2026-12-27: ~82% of the energy below 200 Hz). Closed lid stays 600 Hz.
    float exterior_cutoff_hz = 8000.f; // low-pass when lid fully open
    float closed_cutoff_hz = 600.f;    // low-pass when lid fully closed
    float interior_volume = 1.0f;
    float exterior_volume = 1.0f;
    float radio_volume = 1.0f;         // master volume of the box output
    float target_rms = 0.20f;          // RMS levelling target (0 = off)
    // v0.3.1: era 0.09 — música masterizada (Spotify/MP3) tem RMS ~0.15-0.25,
    // então o leveller prendia no clamp inferior 0.55 e abaixava tudo quase
    // pela metade. Com 0.20 o norm fica ~1.0 em música normal e o clamp
    // 0.55..1.45 só age em faixas muito fora do nível.
    float mixer_low = 0.0001f;         // Spotify mixer level while capturing (vi_radio V_LOW)
    int   log_level = 1;               // 0 = quiet, 1 = normal
    int   ring_ms = 600;               // ring capacity, ms of 48 kHz stereo (v0.1.1: was 300; absorbs capture jitter)
    int   preroll_ms = 60;             // pre-roll before first waveOut write (vi_radio: 60 ms)
};

// ---------------------------------------------------------------------------
// Spatial params, as emitted by MuseSound3D.luau v5 spatial() in ms3d:car.
// distance is in cm from the player to the box point (0,-1.9,0.35) of the car.
// lid 0..100 (% open), pan -85..85, rear 0..100. No cmd field anymore:
// transport is a separate event (ms3d:cmd with named actions) since v0.3.0.
// ---------------------------------------------------------------------------
struct CarParams {
    int inside = 0;
    int distance_cm = 0;
    int lid_pct = 100;
    int pan = 0;
    int rear = 0;
    std::chrono::steady_clock::time_point seen{};
};

// Lock-free-ish snapshot of the latest CarParams (atomics; the event
// callback writes on the script tick thread, the audio thread reads).
struct CarState {
    std::atomic<int> inside{0};
    std::atomic<int> distance_cm{0};
    std::atomic<int> lid_pct{100};
    std::atomic<int> pan{0};
    std::atomic<int> rear{0};
    std::atomic<long long> seen_ms{0};  // steady_clock ms since epoch

    static long long now_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }
    CarParams snapshot() const {
        CarParams p;
        p.inside = inside.load(std::memory_order_acquire);
        p.distance_cm = distance_cm.load(std::memory_order_acquire);
        p.lid_pct = lid_pct.load(std::memory_order_acquire);
        p.pan = pan.load(std::memory_order_acquire);
        p.rear = rear.load(std::memory_order_acquire);
        p.seen = std::chrono::steady_clock::time_point(
            std::chrono::milliseconds(seen_ms.load(std::memory_order_acquire)));
        return p;
    }
    void store(const CarParams& p) {
        inside.store(p.inside, std::memory_order_release);
        distance_cm.store(p.distance_cm, std::memory_order_release);
        lid_pct.store(p.lid_pct, std::memory_order_release);
        pan.store(p.pan, std::memory_order_release);
        rear.store(p.rear, std::memory_order_release);
        seen_ms.store(now_ms(), std::memory_order_release);
    }
};

// ---------------------------------------------------------------------------
// Ring buffer: interleaved float stereo at 48 kHz, one writer (capture),
// one reader (audio/output thread). Mutex + condition variable: simple and
// safe for v0.1; latency is dominated by WASAPI/waveOut, not by this lock.
// ---------------------------------------------------------------------------
class RingBuffer {
public:
    explicit RingBuffer(size_t capacity_frames = 48000 / 2);
    void clear();
    // Push float stereo; returns frames actually stored (drops oldest on overflow).
    size_t push(const float* stereo, size_t frames);
    // Pop up to `frames`; returns frames actually read (0 on underrun).
    size_t pop(float* out, size_t frames);
    size_t available() const;
    size_t capacity_frames() const { return capacity_; }

private:
    mutable std::mutex mutex_;
    std::vector<float> buf_;  // interleaved stereo
    size_t capacity_ = 0;
    size_t head_ = 0;  // write position (frames)
    size_t tail_ = 0;  // read position (frames)
    size_t size_ = 0;  // frames stored
};

}  // namespace glsb
