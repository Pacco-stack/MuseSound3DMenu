// MuseSound3DBox — dsp.h
// Spatial DSP: turns ms3d:car params into per-sample gain / muffling / pan.
// Adapted from:
//   - TheBigRadVIo (GPL-3.0), src/spatial-radio/SpatialMix.h::spatialGain:
//     inside -> {1,1}; outside -> gain (1 - d/35)^2, pan from the angle to
//     the source; SpatialProcessor.h::render: fold stereo to mono, one-pole
//     low-pass, dry/wet blend by "cabin", RMS levelling (clamped 0.55..1.45),
//     limiter at 0.94, gains gliding over ~fadeMs.
//   - Custom Radio (GPL-3.0), src/spatial_dsp.hpp: point-source fold,
//     12 dB/octave low-pass muffling, interaural delay up to 0.65 ms +
//     head shadow, ~40 ms glide so switches do not click.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common.h"

namespace glsb {

// One-pole low-pass state (per channel).
struct LowPass {
    float y = 0.f;
    float alpha = 1.f;  // 1 - exp(-2*pi*fc/rate)
    void set_cutoff(float hz, float rate) {
        alpha = 1.0f - std::exp(-6.2831853f * hz / rate);
    }
    float process(float x) {
        y += (x - y) * alpha;
        return y;
    }
    void reset() { y = 0.f; }
};

class SpatialDsp {
public:
    explicit SpatialDsp(const Config& config) : config_(config) { prepare(48000); }

    void set_config(const Config& config) { config_ = config; }
    void prepare(unsigned rate);
    void reset();

    // Processes `frames` of interleaved float stereo in place (48 kHz).
    // `params` is the latest ms3d:car snapshot; `active` is false when
    // the box source is off (output is then silence, with a fade).
    // Returns true if any audible sample was produced.
    bool process(float* stereo, size_t frames, const CarParams& params, bool active);

    // Current gain — power-preserving (0..~1.5): sqrt(gl^2 + gr^2) equals
    // the base gain under the constant-power pan law, so the 10 s status
    // line shows the real loudness instead of the mean of the two ears
    // (which read low whenever the sound pans to one side — v0.3.1: the
    // log showed 0.29-0.39 at 2 m inside, while the power gain was ~0.9).
    // Used only by the status log (plugin.cpp).
    float current_gain() const {
        return std::sqrt(gain_l_ * gain_l_ + gain_r_ * gain_r_);
    }

    // v0.2.1: user volume multiplier (menu 89 "Volume -" / 90 "Volume +"),
    // 0..1.5 in 0.1 steps, default 1.0. Multiplies radio_volume in
    // compute_targets. Persists while the plugin is loaded: reset() does
    // NOT touch it (activate/deactivate keep the user's volume); only a
    // fresh plugin init starts it at 1.0. Atomic: set from the tick thread
    // (ms3d:cmd handler in plugin.cpp), read from the audio thread.
    float user_volume() const { return user_volume_.load(std::memory_order_acquire); }
    float adjust_user_volume(float delta) {
        float v = std::clamp(user_volume_.load(std::memory_order_acquire) + delta, 0.f, 1.5f);
        user_volume_.store(v, std::memory_order_release);
        return v;
    }

private:
    Config config_;
    std::atomic<float> user_volume_{1.0f};  // v0.2.1: menu 89/90 multiplier
    unsigned rate_ = 48000;
    // Smoothed (gliding) state, ~40 ms time constant (Custom Radio).
    float gain_l_ = 0.f, gain_r_ = 0.f;
    float cutoff_hz_ = 2300.f;
    float dry_ = 1.f;      // 1 = full stereo, 0 = fully muffled mono (TheBigRadVIo "cabin")
    float point_ = 0.f;    // 0 = stereo, 1 = point source (mono fold)
    LowPass lp_l_{}, lp_r_{};
    // Interaural delay: up to 0.65 ms (Custom Radio max_itd_), per channel.
    std::vector<float> delay_l_, delay_r_;
    size_t delay_pos_ = 0;
    float power_ = 0.f;    // slow RMS estimate for levelling
};

}  // namespace glsb
