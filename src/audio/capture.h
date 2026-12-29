// MuseSound3DBox — capture.h
// WASAPI process-loopback capture of the Spotify desktop app.
// Port of the logic in:
//   - vi_radio (c4k3ss, MIT), asi/src/beat.rs: spotify_root() (root
//     Spotify.exe whose parent is not Spotify.exe), loopback_client()
//     (ActivateAudioInterfaceAsync, PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_
//     PROCESS_TREE), 7.1 capture with only the front pair used (issues
//     #11/#19: asking stereo makes Windows fold 8 channels down and lower
//     the level), V_LOW = 0.0001 mixer level with gain x10000, volume
//     saved to a file next to the DLL and restored on stop (close.rs /
//     inject.rs saved_line).
//   - GTA-6-Custom-Radio-Station (kunaiss, GPL-3.0), src/spotify_capture.cpp:
//     open_capture() (same activation params, stereo float 48 kHz,
//     AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM),
//     media_mixer_volume() / media_root() (enumerate IAudioSessionManager2
//     sessions, match Spotify.exe, ISimpleAudioVolume).
// This file captures ONLY. It never touches the game (no wave-player hook,
// no station clone — that is vi_radio inject.rs, deliberately not ported).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

#include "common.h"
#include "log.h"

namespace glsb {

// Callback for captured audio: interleaved float stereo, 48 kHz, already
// multiplied by the capture gain (1 / mixer_low). Called on the capture
// thread; must not block (push to the ring and return).
using CaptureSink = std::function<void(const float* stereo, size_t frames)>;

class SpotifyCapture {
public:
    SpotifyCapture() = default;
    SpotifyCapture(const SpotifyCapture&) = delete;
    SpotifyCapture& operator=(const SpotifyCapture&) = delete;
    ~SpotifyCapture() { stop(); }

    // Starts the capture thread. Returns false if Spotify is not running
    // (caller retries later / logs "Spotify not running"). The mixer is
    // only lowered once audio is actually flowing (see duck()).
    bool start(const Config& config, const std::wstring& dll_dir,
               CaptureSink sink, Logger* log);
    void stop();  // stops the thread, restores the Spotify mixer volume

    // v0.2: true if a Spotify.exe root process exists. If none is running,
    // tries to launch Spotify via its "spotify:" URI and logs the result.
    // Never fatal: the capture thread keeps retrying every 2 s.
    bool ensure_spotify_running();

    bool running() const { return running_.load(std::memory_order_acquire); }
    // v0.3.2: o processo do Spotify existe? (para o play não mandar a
    // tecla para outra sessão de mídia quando o Spotify nem está rodando).
    bool spotify_running();
    // v0.3.8 (portado da v0.3.5): PID raiz do Spotify (0 = não rodando) —
    // para a tecla de mídia ir DIRETO na janela dele (WM_APPCOMMAND) em
    // vez da tecla global, que ia para o YouTube. Mesmo custo de
    // spotify_running() (um snapshot de processos por chamada; só usado
    // no envio da tecla).
    uint32_t spotify_pid();
    bool has_audio() const { return heard_audio_.load(std::memory_order_acquire); }
    // Seconds since the last non-silent packet (for the "Spotify paused?" log).
    double seconds_since_audio() const;

private:
    void thread_main();
    bool open_loopback();   // (re)opens the WASAPI loopback client for Spotify
    void close_loopback();
    void duck();            // lower Spotify in the mixer, save original volume
    void restore_mixer();   // restore the saved volume (also on next start if left low)
    uint32_t find_spotify_root_pid();

    Config config_{};
    std::wstring dll_dir_;
    CaptureSink sink_;
    Logger* log_ = nullptr;

    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
    std::atomic<bool> heard_audio_{false};
    std::atomic<long long> last_audio_ms_{0};
    std::atomic<float> capture_gain_{1.0f};

    // Mixer state (vi_radio pattern): original volume saved to a file next
    // to the DLL so a game crash does not leave Spotify at 0.0001 forever.
    float saved_volume_ = -1.f;
    bool ducked_ = false;
    std::wstring mixer_file_;
};

}  // namespace glsb
