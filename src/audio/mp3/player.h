// MuseSound3DBox — mp3/player.h
// Mp3Player: transport + decode-ahead playback into the shared 48 kHz
// pipeline (ring -> SpatialDsp -> WaveOut, same as Spotify).
//
// Threading: the decode thread decodes ahead into a bounded PCM queue
// (up to 2 s); the audio thread drains it via fill(). Event-thread calls
// (play/pause/next/...) only mutate state under the mutex — the decoder
// itself is touched by the decode thread only. Pause keeps the queued
// audio, so resume is instant. Track end advances immediately to the
// next track (gapless: the queue is never drained between tracks).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "decoder.h"
#include "library.h"

namespace glsb {

class Logger;  // log.h (avoid pulling <windows.h> into this header)

enum class Mp3State { stopped, playing, paused };

class Mp3Player {
public:
    // music_dir: full path of MuseSound3D-Musicas/ (next to the DLL).
    // log may be null (then the player stays quiet).
    explicit Mp3Player(const std::wstring& music_dir, Logger* log = nullptr);
    ~Mp3Player();
    Mp3Player(const Mp3Player&) = delete;
    Mp3Player& operator=(const Mp3Player&) = delete;

    // --- Event-thread API (ms3d:cmd handlers). All thread-safe. ---------
    void play();          // start / resume (re-scans if the library is empty)
    void pause();         // v0.3.1: absolute pause — only playing -> paused
    void toggle_pause();  // playing <-> paused (kept; the menu uses play/pause)
    void next();          // next track (starts playback)
    void prev();          // previous track (starts playback)
    void stop();          // stop: queue cleared, decoder closed
    void next_album();    // first track of the next album (starts playback)
    void prev_album();    // first track of the previous album (starts playback)
    bool rescan();        // re-read the folder; keeps the current track if present
    void shutdown();      // stop the decode thread (plugin shutdown)

    // --- Audio-thread API --------------------------------------------------
    // Fill up to `frames` of 48 kHz float stereo. Returns frames written;
    // 0 when stopped/paused/empty (the audio thread then writes silence).
    size_t fill(float* out, size_t frames);
    // True while actually producing audio (audio-thread silence policy:
    // underruns are only counted while flowing).
    bool is_flowing() const {
        return state_.load(std::memory_order_acquire) == Mp3State::playing;
    }
    bool is_active() const {
        return state_.load(std::memory_order_acquire) != Mp3State::stopped;
    }
    // --- Tick-thread API (ms3d:status) -------------------------------------
    // "Álbum — Faixa" (UTF-8) of the current track, or "" when none.
    std::string current_track_text() const;
    size_t track_index() const { return current_index_.load(std::memory_order_acquire); }
    size_t track_count() const;

private:
    // Linear resampler (input rate -> 48 kHz). One state per track; reset on
    // track change. 44.1 kHz -> 48 kHz is the common case; 48 kHz sources
    // take the copy fast path.
    struct Resampler {
        double step = 1.0;  // input frames per output frame
        double pos = 0.0;   // fractional position in input frames
        float prev_l = 0.f, prev_r = 0.f;
        bool has_prev = false;
        void set_rate(int in_hz);
        void reset() { pos = 0.0; has_prev = false; }
        void process(const float* in, size_t frames, std::vector<float>& out);
    };

    void decode_main();
    // Called with mutex_ held. Decodes one frame into queue_ (resampled);
    // advances/skips tracks on end-of-stream. False = nothing to decode.
    bool decode_one_locked();
    // Open the decoder for current_index_, skipping unreadable tracks.
    // False when nothing in the library is playable (then the player stops).
    bool open_current_locked();
    void log_line(const std::string& s);

    static constexpr size_t kMaxQueueFrames = 48000 * 2;  // 2 s of 48 kHz stereo

    std::wstring music_dir_;
    Logger* log_ = nullptr;
    MusicLibrary library_;
    std::unique_ptr<Mp3Decoder> decoder_;

    std::atomic<Mp3State> state_{Mp3State::stopped};
    std::atomic<size_t> current_index_{0};
    std::atomic<bool> stop_thread_{false};

    std::thread decode_thread_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<float> queue_;  // interleaved float stereo @48 kHz (FIFO)
    size_t queue_head_ = 0;     // consumed frames at the front of queue_
    Resampler resampler_;
    int resample_rate_ = 0;  // rate the resampler is currently set to
    std::string current_text_;  // guarded by mutex_
};

}  // namespace glsb
