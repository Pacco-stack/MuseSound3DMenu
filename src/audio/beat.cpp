// MuseSound3DBox — beat.cpp
// SPDX-License-Identifier: GPL-3.0-or-later
#include "beat.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace glsb {

void BeatTracker::reset() {
    lp_ = 0.f;
    peak_ = 0.f;
    last_bass_ = 0.f;
    last_wave_ = 10000;
    last_emit_ms_ = -1000;
    payload_.clear();
}

bool BeatTracker::feed(const float* stereo, size_t frames, long long now_ms) {
    if (!stereo || frames == 0) return false;
    // One-pole low-pass at ~120 Hz on the mono mix.
    const float alpha = 1.0f - std::exp(-6.2831853f * 120.0f / 48000.0f);
    float block_peak = 0.f;
    float centre = 0.f;
    for (size_t i = 0; i < frames; ++i) {
        const float mono = (stereo[i * 2 + 0] + stereo[i * 2 + 1]) * 0.5f;
        lp_ += (mono - lp_) * alpha;
        block_peak = std::max(block_peak, std::abs(lp_));
        if (i == frames / 2) centre = mono;
    }
    // Peak with fast attack / slow decay (~150 ms) so the cone relaxes
    // between beats instead of jittering every 10 ms block.
    peak_ = std::max(block_peak, peak_ * 0.985f);
    last_bass_ = std::clamp(peak_, 0.f, 1.f);
    last_wave_ = static_cast<int>(std::clamp(centre, -1.f, 1.f) * 10000.f) + 10000;
    if (now_ms - last_emit_ms_ < 45) return false;
    last_emit_ms_ = now_ms;
    char buf[64];
    snprintf(buf, sizeof buf, "{\"bass\":%d,\"wave\":%d}",
             static_cast<int>(last_bass_ * 10000.f), last_wave_);
    payload_ = buf;
    return true;
}

}  // namespace glsb
