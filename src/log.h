// MuseSound3DMenu — log.h / log.cpp
// File logger: MuseSound3DMenu.log next to the DLL.
// Adaptado de MuseSound3DBox v0.3.15 (mesma técnica: Win32 file API,
// sem buffer, sem CRT stdio — sobrevive a __fastfail).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <mutex>
#include <string>

namespace ms3dm {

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

private:
    void* file_ = nullptr;  // FILE*, kept opaque to avoid <cstdio> in the header
    std::mutex mutex_;
};

}  // namespace ms3dm
