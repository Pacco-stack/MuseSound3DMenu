// MuseSound3DBox — output.cpp
// SPDX-License-Identifier: GPL-3.0-or-later
#include "output.h"

#include <algorithm>
#include <cmath>

namespace glsb {

bool WaveOut::open() {
    if (device_) return true;
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = 48000;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
    HWAVEOUT dev = nullptr;
    if (waveOutOpen(&dev, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR || !dev)
        return false;
    device_ = dev;
    // v0.2.3: record which device the mapper picked (the default device
    // at this moment — it does NOT follow a later Windows default change;
    // reopen the game after switching default to move the box sound).
    {
        WAVEOUTCAPS caps{};
        if (waveOutGetDevCaps(reinterpret_cast<UINT_PTR>(dev), &caps, sizeof caps) ==
            MMSYSERR_NOERROR) {
            // WAVEOUTCAPS is wide (UNICODE build): convert the device name
            // to UTF-8 — assigning WCHAR[32] to std::string does not compile.
            char narrow[128] = {};
            WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, narrow,
                                static_cast<int>(sizeof narrow), nullptr, nullptr);
            device_name_ = narrow;
        }
    }
    for (auto& b : blocks_) {
        b.hdr.lpData = reinterpret_cast<LPSTR>(b.pcm);
        b.hdr.dwBufferLength = sizeof(b.pcm);
        b.hdr.dwFlags = 0;
        if (waveOutPrepareHeader(device_, &b.hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            close();
            return false;
        }
        b.prepared = true;
        b.pending = false;
    }
    begin_ramp(true);
    return true;
}

void WaveOut::close() {
    if (!device_) return;
    waveOutReset(device_);
    for (auto& b : blocks_) {
        if (b.prepared) {
            waveOutUnprepareHeader(device_, &b.hdr, sizeof(WAVEHDR));
            b.prepared = false;
        }
        b.pending = false;
    }
    waveOutClose(device_);
    device_ = nullptr;
    device_name_.clear();  // v0.2.3
}

void WaveOut::reset() {
    if (!device_) return;
    waveOutReset(device_);  // marks all queued headers WHDR_DONE
    for (auto& b : blocks_) b.pending = false;
    ramp_ = 0;
    prior_gain_ = 0.f;
}

void WaveOut::begin_ramp(bool cold) {
    attack_ = cold ? 7680 : 1920;  // 160 ms cold, 40 ms warm (Custom Radio)
    ramp_ = 0;
}

WaveOut::Block* WaveOut::free_block() {
    for (size_t tries = 0; tries < kBlockCount; ++tries) {
        Block& b = blocks_[next_];
        next_ = (next_ + 1) % kBlockCount;
        if (!b.busy()) return &b;
    }
    // All 4 blocks still queued: wait for the oldest to finish (<= 10 ms
    // per block in steady state; 100 ms cap so a wedged driver cannot
    // hang the audio thread forever).
    for (int waited = 0; waited < 100; waited += 2) {
        Sleep(2);
        for (auto& b : blocks_)
            if (!b.busy()) return &b;
    }
    return nullptr;
}

bool WaveOut::write_block(const int16_t* pcm, size_t frames) {
    if (!device_ || !pcm) return false;
    Block* b = free_block();
    if (!b) return false;
    // Ramp-in (Custom Radio apply()): smoothstep over the first `attack_`
    // samples so start / resume does not click.
    const size_t n = std::min(frames, kFramesPerBlock);
    for (size_t i = 0; i < n; ++i) {
        float g = 1.0f;
        if (ramp_ < attack_) g = smooth(static_cast<float>(ramp_) / static_cast<float>(attack_ - 1));
        ramp_ = std::min(ramp_ + 1, attack_);
        b->pcm[i * 2 + 0] = static_cast<int16_t>(std::lround(pcm[i * 2 + 0] * g));
        b->pcm[i * 2 + 1] = static_cast<int16_t>(std::lround(pcm[i * 2 + 1] * g));
    }
    for (size_t i = n; i < kFramesPerBlock; ++i) {
        b->pcm[i * 2 + 0] = 0;
        b->pcm[i * 2 + 1] = 0;
    }
    b->hdr.dwBufferLength = sizeof(b->pcm);
    if (waveOutWrite(device_, &b->hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return false;
    b->pending = true;
    return true;
}

bool WaveOut::write_silence() {
    static const int16_t silence[kFramesPerBlock * 2] = {};
    return write_block(silence, kFramesPerBlock);
}

}  // namespace glsb
