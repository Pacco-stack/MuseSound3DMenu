// MuseSound3DMenu — log.cpp
// SPDX-License-Identifier: GPL-3.0-or-later
//
// File logger, rewritten on Win32 file API (CreateFileW/WriteFile) instead
// of CRT stdio (_wfopen_s/fputs). WHY: the offline host crashed with
// exit -1073740791 (0xC0000409) inside Logger::open — the diag file proved
// it: "load_config done" was the last marker, "log.open done" never came,
// and MuseSound3DMenu.log held only the 3-byte BOM, i.e. _wfopen_s
// created the file and the process died before fputs/fflush landed.
// Whatever in the CRT stdio path faulted there, the Win32 path is
// unbuffered and has no locale/ccs machinery to trip over.
// (Copiado da v0.3.15, só o nome do arquivo mudou.)
#include "log.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <windows.h>

namespace glsb {

namespace {
bool write_all(HANDLE f, const char* data, size_t len) {
    DWORD written = 0;
    return WriteFile(f, data, static_cast<DWORD>(len), &written, nullptr) &&
           written == len;
}
}  // namespace

bool Logger::open(const std::wstring& dll_dir) {
    std::wstring path = dll_dir;
    if (!path.empty() && path.back() != L'\\') path += L'\\';
    path += L"MuseSound3DMenu.log";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    SetFilePointer(f, 0, nullptr, FILE_END);  // append
    file_ = f;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char head[128];
    snprintf(head, sizeof head,
             "--- MuseSound3DMenu v0.2.1 start %04u-%02u-%02u %02u:%02u:%02u ---\n",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    write_all(f, head, strlen(head));
    FlushFileBuffers(f);
    return true;
}

void Logger::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_) {
        flush_locked();
        HANDLE f = static_cast<HANDLE>(file_);
        const char* stop = "--- MuseSound3DMenu stop ---\n";
        write_all(f, stop, strlen(stop));
        FlushFileBuffers(f);
        CloseHandle(f);
        file_ = nullptr;
    }
}

void Logger::flush() {
    std::lock_guard<std::mutex> lock(mutex_);
    flush_locked();
}

void Logger::flush_locked() {
    if (!file_ || pending_.empty()) return;
    HANDLE f = static_cast<HANDLE>(file_);
    write_all(f, pending_.data(), pending_.size());
    FlushFileBuffers(f);
    pending_.clear();
    last_flush_ = std::chrono::steady_clock::now();
}

void Logger::write(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!file_) return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[1024];
    const int n = snprintf(buf, sizeof buf, "[%02u:%02u:%02u] %s\n",
                           st.wHour, st.wMinute, st.wSecond, line.c_str());
    if (n <= 0) return;
    // v0.2.1: acumula no buffer; o flush para o disco é no máximo 1x
    // a cada 500 ms ou quando o buffer chega a 4 KB — uma rajada de
    // cliques não para o tick a cada linha (o hitch de 107 ms da v0.2.0).
    pending_.append(buf, static_cast<size_t>(n) < sizeof buf
                             ? static_cast<size_t>(n)
                             : sizeof buf - 1);
    const auto now = std::chrono::steady_clock::now();
    if (pending_.size() >= 4096 ||
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now - last_flush_)
                .count() >= 500) {
        flush_locked();
    }
}

}  // namespace glsb
