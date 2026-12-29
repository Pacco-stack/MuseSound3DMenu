// MuseSound3DMenu — log.h / log.cpp
// File logger: MuseSound3DMenu.log next to the DLL.
// Adaptado de MuseSound3DBox v0.3.15 (mesma técnica: Win32 file API,
// sem CRT stdio — sobrevive a __fastfail).
// v0.2.1 — ESCRITA COM BUFFER: write() só acumula; o flush para o
// disco acontece quando o buffer chega a 4 KB ou 500 ms se passaram
// (ou no close()). Por quê: na v0.2.0 cada linha era WriteFile +
// FlushFileBuffers (sincroniza o disco) — numa rajada de cliques o
// tick drenava ~15 linhas "botao visto" e o vise log registrou
// [WARN] perf hitch: severe 107544us top MuseSound3DMenu 107102us
// (e 24 ms) — o flush por linha, sob o I/O do jogo, é o suspeito
// (a primeira rasterização de fonte foi descartada: as primeiras
// aberturas, às 23:45:16, não tiveram hitch; o hitch veio na
// primeira rajada de cliques, às 23:45:38). O cabeçalho de abertura
// continua com flush imediato (o diagnóstico de crash do open —
// "load_config done" sem "log.open done" na v0.3.15 — precisa dele).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <mutex>
#include <string>

namespace glsb {

class Logger {
public:
    Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    // Opens <dll_dir>\MuseSound3DMenu.log (append). If opening fails,
    // logging is silently dropped — the plugin must never crash for a log.
    bool open(const std::wstring& dll_dir);
    void close();
    bool is_open() const { return file_ != nullptr; }
    void write(const std::string& line);  // thread-safe, one line + \n
    void flush();  // descarrega o buffer pendente (thread-safe)

private:
    void flush_locked();  // com mutex_ já tomado; escreve + FlushFileBuffers

    void* file_ = nullptr;  // FILE*, kept opaque to avoid <cstdio> in the header
    std::mutex mutex_;
    std::string pending_;  // v0.2.1: linhas acumuladas até o flush
    std::chrono::steady_clock::time_point last_flush_{
        std::chrono::steady_clock::now()};
};

}  // namespace glsb
