// MuseSound3DBox — mp3/player.cpp
// Mp3Player implementation.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "player.h"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>  // WideCharToMultiByte/CP_UTF8 (to_utf8) — sem ele, MSVC C2065/C3861
#endif

#include "../log.h"

namespace glsb {

namespace {

std::string to_utf8(const std::wstring& w) {
#ifdef _WIN32
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                      nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                        out.data(), n, nullptr, nullptr);
    return out;
#else
    // Linux only (smoke test): narrow ASCII names losslessly; anything else
    // degrades to '?' instead of failing the build.
    std::string out;
    out.reserve(w.size());
    for (wchar_t c : w) out += (c > 0 && c < 128) ? static_cast<char>(c) : '?';
    return out;
#endif
}

}  // namespace

void Mp3Player::Resampler::set_rate(int in_hz) {
    step = (in_hz > 0) ? (static_cast<double>(in_hz) / 48000.0) : 1.0;
    pos = 0.0;
    has_prev = false;
}

void Mp3Player::Resampler::process(const float* in, size_t frames,
                                   std::vector<float>& out) {
    if (frames == 0) return;
    if (step == 1.0) {
        // 48 kHz source: bit-exact copy, no interpolation.
        out.insert(out.end(), in, in + frames * 2);
        prev_l = in[(frames - 1) * 2];
        prev_r = in[(frames - 1) * 2 + 1];
        has_prev = true;
        pos = 0.0;
        return;
    }
    auto sample = [&](long idx, int ch) -> float {
        if (idx < 0) return has_prev ? (ch == 0 ? prev_l : prev_r) : 0.f;
        if (static_cast<size_t>(idx) >= frames)
            return in[(frames - 1) * 2 + ch];  // hold the last frame
        return in[static_cast<size_t>(idx) * 2 + ch];
    };
    while (pos < static_cast<double>(frames)) {
        const long i = static_cast<long>(pos);
        const float f = static_cast<float>(pos - static_cast<double>(i));
        const float l = sample(i, 0) + (sample(i + 1, 0) - sample(i, 0)) * f;
        const float r = sample(i, 1) + (sample(i + 1, 1) - sample(i, 1)) * f;
        out.push_back(l);
        out.push_back(r);
        pos += step;
    }
    pos -= static_cast<double>(frames);
    prev_l = in[(frames - 1) * 2];
    prev_r = in[(frames - 1) * 2 + 1];
    has_prev = true;
}

Mp3Player::Mp3Player(const std::wstring& music_dir, Logger* log)
    : music_dir_(music_dir), log_(log) {
    library_.rescan(music_dir_);
    // The decode thread waits on cv_ until there is work; starting it here
    // keeps the lifecycle simple (all members it touches are initialized:
    // the thread is the last member declared, constructed in the body).
    decode_thread_ = std::thread(&Mp3Player::decode_main, this);
}

Mp3Player::~Mp3Player() { shutdown(); }

void Mp3Player::shutdown() {
    bool expected = false;
    if (!stop_thread_.compare_exchange_strong(expected, true)) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.store(Mp3State::stopped, std::memory_order_release);
    }
    cv_.notify_all();
    if (decode_thread_.joinable()) decode_thread_.join();
}

void Mp3Player::log_line(const std::string& s) {
    if (log_) log_->write("mp3: " + s);
}

size_t Mp3Player::track_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return library_.track_count();
}

std::string Mp3Player::current_track_text() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_text_;
}

void Mp3Player::play() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) == Mp3State::paused) {
        state_.store(Mp3State::playing, std::memory_order_release);
        cv_.notify_all();
        return;
    }
    if (state_.load(std::memory_order_acquire) == Mp3State::playing) return;
    if (library_.empty()) library_.rescan(music_dir_);
    if (library_.empty()) {
        log_line("play sem efeito: pasta vazia ou ausente (" +
                 to_utf8(music_dir_) + ")");
        return;
    }
    queue_.clear();
    queue_head_ = 0;
    decoder_.reset();
    resampler_.reset();
    state_.store(Mp3State::playing, std::memory_order_release);
    cv_.notify_all();
}

void Mp3Player::pause() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) == Mp3State::playing) {
        state_.store(Mp3State::paused, std::memory_order_release);
    }
}

void Mp3Player::toggle_pause() {
    std::lock_guard<std::mutex> lock(mutex_);
    const Mp3State s = state_.load(std::memory_order_acquire);
    if (s == Mp3State::playing) {
        state_.store(Mp3State::paused, std::memory_order_release);
    } else if (s == Mp3State::paused) {
        state_.store(Mp3State::playing, std::memory_order_release);
        cv_.notify_all();
    }
}

void Mp3Player::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.store(Mp3State::stopped, std::memory_order_release);
    queue_.clear();
    queue_head_ = 0;
    decoder_.reset();
    current_text_.clear();
    cv_.notify_all();
}

void Mp3Player::next() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (library_.empty()) return;
    current_index_.store(library_.next_track(current_index_.load(std::memory_order_acquire)),
                         std::memory_order_release);
    queue_.clear();
    queue_head_ = 0;
    decoder_.reset();
    resampler_.reset();
    state_.store(Mp3State::playing, std::memory_order_release);
    cv_.notify_all();
}

void Mp3Player::prev() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (library_.empty()) return;
    current_index_.store(library_.prev_track(current_index_.load(std::memory_order_acquire)),
                         std::memory_order_release);
    queue_.clear();
    queue_head_ = 0;
    decoder_.reset();
    resampler_.reset();
    state_.store(Mp3State::playing, std::memory_order_release);
    cv_.notify_all();
}

void Mp3Player::next_album() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (library_.empty()) return;
    current_index_.store(library_.next_album_first(current_index_.load(std::memory_order_acquire)),
                         std::memory_order_release);
    queue_.clear();
    queue_head_ = 0;
    decoder_.reset();
    resampler_.reset();
    state_.store(Mp3State::playing, std::memory_order_release);
    cv_.notify_all();
}

void Mp3Player::prev_album() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (library_.empty()) return;
    current_index_.store(library_.prev_album_first(current_index_.load(std::memory_order_acquire)),
                         std::memory_order_release);
    queue_.clear();
    queue_head_ = 0;
    decoder_.reset();
    resampler_.reset();
    state_.store(Mp3State::playing, std::memory_order_release);
    cv_.notify_all();
}

bool Mp3Player::rescan() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::wstring keep;
    if (!library_.empty()) {
        const Track* cur =
            library_.track(current_index_.load(std::memory_order_acquire));
        if (cur) keep = cur->path;
    }
    if (!library_.rescan(music_dir_)) {
        log_line("rescan falhou: pasta ausente");
        return false;
    }
    if (!keep.empty()) {
        const size_t found = library_.find_by_path(keep);
        current_index_.store(found < library_.track_count() ? found : 0,
                             std::memory_order_release);
    } else {
        current_index_.store(0, std::memory_order_release);
    }
    log_line("rescan: " + std::to_string(library_.track_count()) + " faixas, " +
             std::to_string(library_.album_count()) + " albuns");
    return true;
}

size_t Mp3Player::fill(float* out, size_t frames) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) != Mp3State::playing) return 0;
    const size_t avail = (queue_.size() - queue_head_) / 2;
    const size_t take = std::min(avail, frames);
    if (take > 0) {
        std::memcpy(out, queue_.data() + queue_head_ * 2, take * 2 * sizeof(float));
        queue_head_ += take;
        if (queue_head_ * 2 >= queue_.size()) {
            queue_.clear();
            queue_head_ = 0;
        } else if (queue_head_ > kMaxQueueFrames) {
            // Compact the consumed front so the vector doesn't grow forever.
            queue_.erase(queue_.begin(),
                         queue_.begin() + static_cast<std::ptrdiff_t>(queue_head_ * 2));
            queue_head_ = 0;
        }
        // v0.3.1: acorda a thread de decode — ela dorme no cv_ enquanto
        // a fila esta cheia, e SÓ o fill() abre espaco nela. Sem este
        // notify, o decoder nunca mais acordava: a caixa tocava ~2 s
        // (a fila) e depois ficava muda para sempre, ate o usuario
        // apertar play/next. Achado pelo smoke test da v0.3.1 (o teste
        // da Fase 3 drenava menos que a fila ou chamava next() no meio,
        // que notifica — o deadlock nao aparecia).
        cv_.notify_all();
    }
    return take;
}

bool Mp3Player::open_current_locked() {
    const size_t total = library_.track_count();
    if (total == 0) return false;
    size_t idx = current_index_.load(std::memory_order_acquire);
    for (size_t tried = 0; tried < total; ++tried) {
        const Track* t = library_.track(idx);
        if (!t) break;
        decoder_ = std::make_unique<Mp3Decoder>();
        if (decoder_->open(t->path)) {
            current_index_.store(idx, std::memory_order_release);
            current_text_ = to_utf8(t->album) + " — " + to_utf8(t->title);
            resampler_.reset();
            resample_rate_ = 0;  // decode_one_locked sets it on the 1st frame
            return true;
        }
        decoder_.reset();
        idx = library_.next_track(idx);
    }
    return false;  // nothing in the library opens
}

bool Mp3Player::decode_one_locked() {
    if (state_.load(std::memory_order_acquire) != Mp3State::playing) return false;
    if (!decoder_ && !open_current_locked()) {
        state_.store(Mp3State::stopped, std::memory_order_release);
        log_line("parado: nenhuma faixa legivel na pasta");
        return false;
    }
    DecodedFrame frame = decoder_->decode_next();
    if (frame.frames == 0) {
        // End of track (or an unreadable file): advance immediately —
        // gapless, the queue is never drained between tracks.
        current_index_.store(library_.next_track(current_index_.load(std::memory_order_acquire)),
                             std::memory_order_release);
        decoder_.reset();
        return true;  // caller loops at once to open the next track
    }
    // set_rate() resets the phase — only call it when the rate actually
    // changes (normally once per track, on the first frame).
    if (frame.rate_hz != resample_rate_) {
        resampler_.set_rate(frame.rate_hz);
        resample_rate_ = frame.rate_hz;
    }
    std::vector<float> pcm48;
    pcm48.reserve(frame.frames * 2 + 64);
    resampler_.process(frame.pcm.data(), frame.frames, pcm48);
    queue_.insert(queue_.end(), pcm48.begin(), pcm48.end());
    return true;
}

void Mp3Player::decode_main() {
    while (!stop_thread_.load(std::memory_order_acquire)) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [&] {
            return stop_thread_.load(std::memory_order_acquire) ||
                   (state_.load(std::memory_order_acquire) == Mp3State::playing &&
                    (queue_.size() - queue_head_) / 2 < kMaxQueueFrames);
        });
        if (stop_thread_.load(std::memory_order_acquire)) break;
        // Decode one frame while holding the lock (~0.2 ms): the decoder,
        // the queue and the state can only change under this same lock, so
        // stop()/next() can never race a decode in flight.
        decode_one_locked();
    }
}

}  // namespace glsb
