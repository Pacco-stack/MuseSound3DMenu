// MuseSound3DBox — mp3/decoder.cpp
// Mp3Decoder implementation (minimp3, float output, streaming).
// SPDX-License-Identifier: GPL-3.0-or-later
#define MINIMP3_IMPLEMENTATION
#include "decoder.h"

#include <algorithm>
#include <cstring>

namespace glsb {

bool Mp3Decoder::open(const std::wstring& path) {
    close();
#ifdef _WIN32
    if (_wfopen_s(&file_, path.c_str(), L"rb") != 0) file_ = nullptr;
#else
    // Linux only (syntax check / smoke test): narrow the path.
    std::string narrow(path.begin(), path.end());
    file_ = std::fopen(narrow.c_str(), "rb");
#endif
    if (!file_) return false;
    mp3dec_init(&dec_);
    in_len_ = 0;
    in_pos_ = 0;
    eof_ = false;
    // Skip an ID3v2 tag at the start (10-byte header + syncsafe size) so
    // the decoder never has to chew through megabytes of cover art.
    std::uint8_t head[10]{};
    if (std::fread(head, 1, sizeof head, file_) == sizeof head &&
        std::memcmp(head, "ID3", 3) == 0) {
        const long skip = 10 + ((head[6] & 0x7f) << 21) + ((head[7] & 0x7f) << 14) +
                          ((head[8] & 0x7f) << 7) + (head[9] & 0x7f);
        std::fseek(file_, skip, SEEK_SET);
    } else {
        std::fseek(file_, 0, SEEK_SET);
    }
    return true;
}

void Mp3Decoder::close() {
    if (file_) {
        std::fclose(file_);
        file_ = nullptr;
    }
    in_len_ = 0;
    in_pos_ = 0;
    eof_ = false;
}

bool Mp3Decoder::fill() {
    if (eof_) return false;
    if (in_pos_ > 0 && in_pos_ < in_len_) {
        std::memmove(inbuf_.data(), inbuf_.data() + in_pos_, in_len_ - in_pos_);
        in_len_ -= in_pos_;
        in_pos_ = 0;
    } else if (in_pos_ >= in_len_) {
        in_len_ = 0;
        in_pos_ = 0;
    }
    const size_t got = std::fread(inbuf_.data() + in_len_, 1, kInBufSize - in_len_, file_);
    if (got == 0) {
        eof_ = true;
        return false;
    }
    in_len_ += got;
    return true;
}

DecodedFrame Mp3Decoder::decode_next() {
    DecodedFrame out;
    if (!file_) {
        out.end_of_stream = true;
        return out;
    }
    size_t skipped = 0;
    while (true) {
        const size_t avail = in_len_ - in_pos_;
        if (avail == 0) {
            if (!fill()) {
                out.end_of_stream = true;
                return out;
            }
            continue;
        }
        // v0.3.1: NUNCA entrega ao minimp3 um buffer que pode terminar
        // no meio de um frame. Ao receber um frame parcial, o minimp3
        // zera o estado do decoder (memset em mp3dec_decode_frame — perde
        // o bit reservoir) e as 2 frames seguintes falham tambem: o
        // codigo antigo perdia ~2-3 frames por refill (25 frames num
        // MP3 de 10 s; numa faixa de 3 min seriam ~15 s, com um engasgo
        // a cada ~1 s de audio). Um frame MP3 tem no max 1728 bytes
        // (+1 de padding); com avail >= 2048 o frame em in_pos_ esta
        // sempre inteiro no buffer. Se o refill falhar, e fim de
        // arquivo: fill() marca eof_ e o loop continua — o guard passa
        // (eof_) e o rabo do arquivo ainda e decodificado. Achado pelo
        // smoke test da v0.3.1 (o teste da Fase 3 usava faixas de 2 s e
        // a perda cabia na tolerancia).
        if (!eof_ && avail < 2048) {
            fill();
            continue;
        }
        mp3dec_frame_info_t info{};
        const int samples = mp3dec_decode_frame(
            &dec_, inbuf_.data() + in_pos_, static_cast<int>(avail),
            pcm_.data(), &info);
        if (samples > 0) {
            in_pos_ += static_cast<size_t>(info.frame_bytes);
            out.frames = static_cast<size_t>(samples);
            out.rate_hz = info.hz;
            out.channels = info.channels;
            if (info.channels == 1) {
                // Mono -> stereo: duplicate each sample.
                out.pcm.resize(static_cast<size_t>(samples) * 2);
                for (size_t i = static_cast<size_t>(samples); i-- > 0;) {
                    out.pcm[i * 2] = pcm_[i];
                    out.pcm[i * 2 + 1] = pcm_[i];
                }
            } else {
                out.pcm.assign(pcm_.data(),
                               pcm_.data() + static_cast<size_t>(samples) * 2);
            }
            return out;
        }
        if (info.frame_bytes > 0) {
            // Skipped junk (ID3 block, garbage): advance past it. Com o
            // guard acima, a regiao pulada nunca alcanca o fim do buffer
            // quando ha um frame valido em in_pos_ — frame parcial nao
            // chega a ser entregue ao decoder.
            in_pos_ += static_cast<size_t>(info.frame_bytes);
            continue;
        }
        // frame_bytes == 0: ou um frame parcial no fim do buffer
        // (recarrega e tenta de novo) ou um byte ruim (pula). Se o
        // refill falhar (EOF), o loop continua com eof_ marcado e o
        // rabo ainda e tentado — nao retorna EOS com dado no buffer.
        if (!eof_ && avail < kInBufSize / 2) {
            fill();
            continue;
        }
        ++in_pos_;
        if (++skipped > kMaxSkipBytes) {
            out.end_of_stream = true;  // not an MP3 (or hopelessly corrupt)
            return out;
        }
    }
}

}  // namespace glsb
