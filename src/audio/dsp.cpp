// MuseSound3DBox — dsp.cpp
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace glsb {
namespace {

// Map ms3d:car -> DSP targets (PLAN.md §2.3).
//   v0.2.2: ONE gain law for inside and outside — distance falloff
//   (1 - d/range)^2 with constant-power pan. Before, inside was a flat
//   interior_volume (1.0) while outside fell with distance, so getting
//   into the car made the music jump much louder (e.g. 0.30 outside at
//   12 m -> 1.00 inside). Inside now only differs in EQ: no muffling
//   (cutoff 20000), full stereo (dry 1.0, point 0.0). The .ini
//   InteriorVolume/ExteriorVolume still scale each side if wanted.
//   lid: cutoff interpolates closed_cutoff_hz (lid 0) -> exterior_cutoff_hz
//        (lid 100); rear adds muffling (sound "from behind the car").
//        v0.3.3: the lid also muffles INSIDE the car. Before, the inside
//        branch ignored lid entirely (cutoff 20000, dry 1.0, point 0.0),
//        so a closed trunk muffled the sound outside but NOT inside
//        (Juan's v0.3.2 video). The lid now affects both cases with the
//        same interpolation shape; inside, the endpoints are the cabin's
//        (closed 1500 Hz, not 600 — the door-speaker cabin mix keeps the
//        treble alive, so driving with the trunk closed does not go dead).
//   pan -85..85 -> -1..1, constant-power stereo gains.
struct Targets {
    float gain_l, gain_r;
    float cutoff_hz;
    float dry;    // stereo dryness: 1 inside, less outside/closed
    float point;  // mono fold: 0 inside, more outside
};

// v0.2.1: user_volume is the menu 89/90 multiplier (0..1.5, default 1.0);
// it multiplies radio_volume in both branches (inside and outside).
Targets compute_targets(const Config& c, const CarParams& p, bool active, float user_volume) {
    if (!active) return {0.f, 0.f, c.exterior_cutoff_hz, 0.f, 0.f};
    const float distance_m = p.distance_cm / 100.0f;
    if (distance_m >= c.range_m) return {0.f, 0.f, c.exterior_cutoff_hz, 0.f, 0.f};
    const float norm = distance_m / c.range_m;
    // v0.2.2: same distance falloff + pan law inside and outside, so the
    // volume no longer jumps when entering/exiting the car. Inside only
    // keeps no muffling and full stereo (see the branch below).
    const float base = (p.inside == 1 ? c.interior_volume : c.exterior_volume)
                           * c.radio_volume * user_volume * (1.f - norm) * (1.f - norm);
    const float pan = std::clamp(p.pan / 85.0f, -1.0f, 1.0f);
    // Constant-power pan law (TheBigRadVIo spatialGain): centre pan gives
    // 0.707 * gain per ear, hard pan gives gain on one ear, 0 on the other.
    const float gl = base * std::sqrt((1.f - pan) * 0.5f);
    const float gr = base * std::sqrt((1.f + pan) * 0.5f);
    const float lid = std::clamp(p.lid_pct / 100.0f, 0.f, 1.f);
    if (p.inside == 1) {
        // v0.3.3: o lid afeta o som DENTRO também (antes, este ramo
        // devolvia cutoff 20000 / dry 1.0 / point 0.0 e ignorava o lid —
        // o porta-malas fechado abafava fora e não abafava dentro).
        // Mesma lei de interpolação de fora, com os extremos da cabine:
        // fechado = 1500 Hz (o mix de cabine mantém o agudo vivo; 600 Hz
        // deixaria o carro mudo de agudo dirigindo com a tampa fechada),
        // aberto = 20000 Hz; dry 0.5 -> 1.0, point 0.3 -> 0.0.
        const float cutoff = 1500.f + (20000.f - 1500.f) * lid;
        const float dry = 0.5f + 0.5f * lid;
        const float point = 0.3f * (1.f - lid);
        return {gl, gr, cutoff, dry, point};
    }
    float cutoff = c.closed_cutoff_hz + (c.exterior_cutoff_hz - c.closed_cutoff_hz) * lid;
    cutoff *= 1.0f - 0.5f * std::clamp(p.rear / 100.0f, 0.f, 1.f);
    const float dry = 0.35f + 0.65f * lid;   // closed lid: mostly muffled
    const float point = 0.6f;                // outside: a point source
    return {gl, gr, cutoff, dry, point};
}

}  // namespace

void SpatialDsp::prepare(unsigned rate) {
    rate_ = rate;
    const size_t delay_len = static_cast<size_t>(rate * 0.002f) + 4;
    delay_l_.assign(delay_len, 0.f);
    delay_r_.assign(delay_len, 0.f);
    delay_pos_ = 0;
    lp_l_.reset();
    lp_r_.reset();
    power_ = 0.f;
}

void SpatialDsp::reset() {
    gain_l_ = gain_r_ = 0.f;
    dry_ = 1.f;
    point_ = 0.f;
    cutoff_hz_ = config_.exterior_cutoff_hz;
    lp_l_.reset();
    lp_r_.reset();
    power_ = 0.f;
    std::fill(delay_l_.begin(), delay_l_.end(), 0.f);
    std::fill(delay_r_.begin(), delay_r_.end(), 0.f);
    delay_pos_ = 0;
}

bool SpatialDsp::process(float* stereo, size_t frames, const CarParams& params, bool active) {
    if (!stereo || frames == 0) return false;
    const Targets t = compute_targets(config_, params, active, user_volume_.load(std::memory_order_acquire));
    // Glide time constant ~40 ms (Custom Radio spatial_dsp.hpp).
    const float sm = 1.0f - std::exp(-1.0f / (0.04f * static_cast<float>(rate_)));
    const float max_itd = rate_ * 0.00065f;  // 0.65 ms interaural delay
    const float pan = std::clamp(params.pan / 85.0f, -1.0f, 1.0f);
    bool audible = false;

    // Slow RMS levelling (TheBigRadVIo SpatialProcessor: clamp 0.55..1.45).
    double energy = 0.0;
    float peak = 0.f;
    for (size_t i = 0; i < frames * 2; ++i) {
        const float s = stereo[i];
        peak = std::max(peak, std::abs(s));
        energy += static_cast<double>(s) * s;
    }
    const float seconds = static_cast<float>(frames) / rate_;
    const float block_power = static_cast<float>(energy / (frames * 2));
    if (block_power > 0.0001f) {
        if (power_ <= 0.f) power_ = block_power;
        power_ += (1.0f - std::exp(-seconds / 4.0f)) * (block_power - power_);
    }
    const float norm = config_.target_rms > 0.f && power_ > 0.f
                           ? std::clamp(config_.target_rms / std::sqrt(power_), 0.55f, 1.45f)
                           : 1.0f;

    for (size_t i = 0; i < frames; ++i) {
        // Glide towards the targets (no clicks on switches).
        gain_l_ += (t.gain_l - gain_l_) * sm;
        gain_r_ += (t.gain_r - gain_r_) * sm;
        cutoff_hz_ += (t.cutoff_hz - cutoff_hz_) * sm;
        dry_ += (t.dry - dry_) * sm;
        point_ += (t.point - point_) * sm;
        lp_l_.set_cutoff(cutoff_hz_, static_cast<float>(rate_));
        lp_r_.set_cutoff(cutoff_hz_, static_cast<float>(rate_));

        float left = stereo[i * 2 + 0];
        float right = stereo[i * 2 + 1];
        const float mono = (left + right) * 0.5f;
        // Point-source fold (Custom Radio): stereo -> mono as point_ grows.
        left = left + (mono - left) * point_;
        right = right + (mono - right) * point_;
        // Muffling: one-pole low-pass on the folded signal (TheBigRadVIo:
        // filtered mono, then dry/wet blend per channel).
        const float fl = lp_l_.process(left);
        const float fr = lp_r_.process(right);
        left = fl + (left - fl) * dry_;
        right = fr + (right - fr) * dry_;

        // Interaural delay + head shadow (Custom Radio): the ear facing
        // away hears the sound later, duller and a little quieter.
        delay_l_[delay_pos_] = left;
        delay_r_[delay_pos_] = right;
        const float far_l = pan > 0.f ? pan : 0.f;   // source right -> left ear far
        const float far_r = pan < 0.f ? -pan : 0.f;
        auto delayed = [&](const std::vector<float>& d, float far) {
            const float samples = far * max_itd;
            const int di = static_cast<int>(samples);
            const float frac = samples - di;
            const size_t len = d.size();
            const size_t p0 = (delay_pos_ + len - static_cast<size_t>(di)) % len;
            const size_t p1 = (p0 + len - 1) % len;
            return d[p0] * (1.f - frac) + d[p1] * frac;
        };
        left = delayed(delay_l_, far_l) * (1.0f - 0.3f * far_l);
        right = delayed(delay_r_, far_r) * (1.0f - 0.3f * far_r);
        delay_pos_ = (delay_pos_ + 1) % delay_l_.size();

        // Gain, RMS levelling, limiter at 0.94 (TheBigRadVIo).
        float out_l = left * gain_l_ * norm;
        float out_r = right * gain_r_ * norm;
        const float m = std::max(std::abs(out_l), std::abs(out_r));
        if (m > 0.94f) {
            const float s = 0.94f / m;
            out_l *= s;
            out_r *= s;
        }
        if (out_l != 0.f || out_r != 0.f) audible = true;
        stereo[i * 2 + 0] = std::clamp(out_l, -0.98f, 0.98f);
        stereo[i * 2 + 1] = std::clamp(out_r, -0.98f, 0.98f);
    }
    (void)peak;
    return audible;
}

}  // namespace glsb
