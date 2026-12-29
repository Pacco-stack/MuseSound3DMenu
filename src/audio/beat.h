// MuseSound3DBox — beat.h / beat.cpp
// Bass envelope for ms3d:beat, so MuseSound3D.luau folderBeat() pulses
// the box cone/LEDs in time with the Spotify audio that is actually going
// to the box (same PCM, so the pulse cannot drift from the sound — PLAN §3).
// Format (PLAN.md §2.3, as the old folder player emitted it):
//   {"bass":0..10000,"wave":0..20000}
//   bass  = low-passed (~120 Hz) peak * 10000   (folderBeat: peak = bass/10000)
//   wave  = mono sample * 10000 + 10000        (folderBeat: (wave-10000)/10000)
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace glsb {

class BeatTracker {
public:
    void reset();
    // Feed one block of interleaved float stereo (48 kHz, pre-DSP, so the
    // beat follows the music even when the spatial gain is low outside).
    // Returns true when a new beat payload is ready to emit (throttled to
    // at most one per 45 ms, matching the .luau musicUpdate tick).
    bool feed(const float* stereo, size_t frames, long long now_ms);
    std::string payload() const { return payload_; }
    float last_bass() const { return last_bass_; }

private:
    float lp_ = 0.f;          // one-pole low-pass state (~120 Hz)
    float peak_ = 0.f;        // decaying peak of the low-passed mono
    float last_bass_ = 0.f;   // 0..1
    int last_wave_ = 10000;
    long long last_emit_ms_ = -1000;
    std::string payload_;
};

}  // namespace glsb
