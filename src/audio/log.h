// MuseSound3DBox — log.h / log.cpp
// File logger: MuseSound3DBox.log next to the DLL.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <mutex>
#include <string>

namespace glsb {

class Logger {
public:
    Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    // Opens <dll_dir>\MuseSound3DBox.log (append). If opening fails,
    // logging is silently dropped — the plugin must never crash for a log.
    bool open(const std::wstring& dll_dir);
    void close();
    bool is_open() const { return file_ != nullptr; }
    void write(const std::string& line);  // thread-safe, one line + \n

private:
    void* file_ = nullptr;  // FILE*, kept opaque to avoid <cstdio> in the header
    std::mutex mutex_;
};

}  // namespace glsb
