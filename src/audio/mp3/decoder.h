// MuseSound3DBox — mp3/decoder.h
// Streaming MP3 decoder (minimp3, vendored in minimp3.h — public domain,
// CC0, https://github.com/lieff/minimp3). Decodes one frame at a time from
// disk; the whole file is never loaded into memory.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Float output: decoded PCM comes out as float stereo in [-1, 1], which is
// what the 48 kHz pipeline (SpatialDsp / WaveOut) consumes.
#define MINIMP3_FLOAT_OUTPUT
#include "minimp3.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace glsb {

// One decoded MP3 frame, already expanded to interleaved float stereo.
// rate_hz is the file's native rate (usually 44100); the player resamples
// to the 48 kHz pipeline rate. frames == 0 means end of stream / error.
struct DecodedFrame {
    std::vector<float> pcm;  // interleaved stereo, size frames * 2
    size_t frames = 0;
    int rate_hz = 0;
    int channels = 0;
    bool end_of_stream = false;
};

// Minimal streaming decoder interface. FLAC/Opus later implement it behind
// the same interface, without touching the player.
class IDecoder {
public:
    virtual ~IDecoder() = default;
    // false: file missing or not openable (the player then skips the track).
    virtual bool open(const std::wstring& path) = 0;
    // One frame. At end of stream returns frames == 0, end_of_stream == true.
    // A corrupt frame mid-file is skipped internally, not fatal.
    virtual DecodedFrame decode_next() = 0;
    virtual void close() = 0;
    virtual bool is_open() const = 0;
};

class Mp3Decoder : public IDecoder {
public:
    Mp3Decoder() = default;
    Mp3Decoder(const Mp3Decoder&) = delete;
    Mp3Decoder& operator=(const Mp3Decoder&) = delete;
    ~Mp3Decoder() override { close(); }

    bool open(const std::wstring& path) override;
    DecodedFrame decode_next() override;
    void close() override;
    bool is_open() const override { return file_ != nullptr; }

private:
    // 16 KB input buffer: an MP3 frame is at most ~1.5 KB (320 kbps), so a
    // partial frame at the end of the buffer is rare and handled by refill.
    static constexpr size_t kInBufSize = 16384;
    static constexpr size_t kMaxSkipBytes = 8192;  // junk tolerated per frame

    bool fill();  // read more input; false when the file is exhausted

    std::FILE* file_ = nullptr;
    mp3dec_t dec_{};
    std::vector<std::uint8_t> inbuf_ = std::vector<std::uint8_t>(kInBufSize);
    size_t in_len_ = 0;  // valid bytes in inbuf_
    size_t in_pos_ = 0;  // read position inside inbuf_
    bool eof_ = false;
    std::vector<float> pcm_ = std::vector<float>(MINIMP3_MAX_SAMPLES_PER_FRAME);
};

}  // namespace glsb
