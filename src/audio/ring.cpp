// MuseSound3DBox — ring buffer implementation (see common.h).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "common.h"

#include <algorithm>
#include <cstring>

namespace glsb {

RingBuffer::RingBuffer(size_t capacity_frames) : capacity_(capacity_frames) {
    buf_.assign(capacity_ * 2, 0.f);
}

void RingBuffer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    head_ = tail_ = size_ = 0;
}

size_t RingBuffer::push(const float* stereo, size_t frames) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (capacity_ == 0 || !stereo) return 0;
    // Overflow: drop the oldest frames so the newest audio is never delayed
    // by a stale backlog (a full ring means the reader is stuck; music
    // must stay live, not lag seconds behind Spotify).
    if (frames >= capacity_) {
        stereo += (frames - capacity_) * 2;
        frames = capacity_;
    }
    if (size_ + frames > capacity_) {
        const size_t drop = size_ + frames - capacity_;
        tail_ = (tail_ + drop) % capacity_;
        size_ -= drop;
    }
    size_t written = 0;
    while (written < frames) {
        const size_t chunk = std::min(frames - written, capacity_ - head_);
        std::memcpy(&buf_[head_ * 2], stereo + written * 2, chunk * 2 * sizeof(float));
        head_ = (head_ + chunk) % capacity_;
        written += chunk;
    }
    size_ += frames;
    return frames;
}

size_t RingBuffer::pop(float* out, size_t frames) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!out) return 0;
    const size_t n = std::min(frames, size_);
    size_t read = 0;
    while (read < n) {
        const size_t chunk = std::min(n - read, capacity_ - tail_);
        std::memcpy(out + read * 2, &buf_[tail_ * 2], chunk * 2 * sizeof(float));
        tail_ = (tail_ + chunk) % capacity_;
        read += chunk;
    }
    size_ -= n;
    return n;
}

size_t RingBuffer::available() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return size_;
}

}  // namespace glsb
