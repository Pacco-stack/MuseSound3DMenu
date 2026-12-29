// MuseSound3DBox — output.h
// WinMM waveOut output, modelled on Custom Radio's SpotifyParkedOutput
// (src/spotify_parked_output.hpp, GPL-3.0): 48 kHz stereo 16-bit PCM,
// 480-frame (10 ms) blocks, 4 blocks, cold ramp 160 ms / warm ramp 40 ms.
// The v0.3.0 MP3 engine uses the same WinMM waveOut* API for folder MP3s.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <windows.h>
#include <mmsystem.h>

namespace glsb {

class WaveOut {
public:
    WaveOut() = default;
    WaveOut(const WaveOut&) = delete;
    WaveOut& operator=(const WaveOut&) = delete;
    ~WaveOut() { close(); }

    // v0.1.1: 8 x 20 ms blocks = 160 ms of output buffering (was 4 x 10 ms
    // = 40 ms). The first build stuttered ("cortando/falhando") in-game:
    // under a heavy game a normal-priority audio thread can be starved
    // for >40 ms, and waveOut then runs dry. 160 ms absorbs that jitter;
    // the extra ~120 ms of latency is inaudible for a speaker box.
    static constexpr size_t kFramesPerBlock = 960;  // 20 ms at 48 kHz
    static constexpr size_t kBlockCount = 8;

    bool open();   // reserves the device + headers; writes nothing yet
    void close();
    bool is_open() const { return device_ != nullptr; }
    // v0.2.3: friendly name of the device waveOut actually opened
    // (WAVE_MAPPER = the default device at open time). Logged by the
    // plugin so a "sound on the speakers, not the headphone" report can
    // be diagnosed from the log alone.
    const std::string& device_name() const { return device_name_; }

    // Writes one block (kFramesPerBlock) of interleaved int16 stereo.
    // Blocks (up to ~160 ms) if all headers are still queued — this paces
    // the audio thread to real time. Returns false on device failure.
    bool write_block(const int16_t* pcm, size_t frames);
    // Writes silence blocks (used on underrun / pause so waveOut keeps time).
    bool write_silence();
    // Drain + reset: stops sound immediately (cmd=4 / shutdown).
    void reset();
    // Begin a fade-in: cold start = 160 ms ramp, warm restart = 40 ms.
    void begin_ramp(bool cold);

private:
    struct Block {
        WAVEHDR hdr{};
        int16_t pcm[kFramesPerBlock * 2]{};
        bool prepared = false;
        bool pending = false;
        bool busy() const {
            if (!pending) return false;
            return !(hdr.dwFlags & WHDR_DONE);
        }
    };
    std::array<Block, kBlockCount> blocks_{};
    size_t next_ = 0;
    HWAVEOUT device_ = nullptr;
    std::string device_name_;  // v0.2.3: filled in open()
    unsigned ramp_ = 0;
    unsigned attack_ = 7680;  // 160 ms at 48 kHz (cold), 1920 (40 ms) warm
    float prior_gain_ = 0.f;

    Block* free_block();  // waits for a WHDR_DONE block; nullptr on failure
    static float smooth(float x) { return x * x * (3.f - 2.f * x); }
};

}  // namespace glsb
