#include "log.h"
#include <windows.h>
#include <chrono>
#include <ctime>
#include <codecvt>

namespace ms3dm {

void Logger::open(const std::wstring& dll_dir)
{
    std::wstring path = dll_dir;
    if (!path.empty() && path.back() != L'\\') path += L'\\';
    path += L"MuseSound3DMenu.log";
    file_.open(path, std::ios::out | std::ios::app);
    if (file_.is_open()) {
        auto now = std::chrono::system_clock::now();
        auto time_t_now = std::chrono::system_clock::to_time_t(now);
        file_ << "--- MuseSound3DMenu v1.0 start "
              << std::ctime(&time_t_now);
        file_.flush();
    }
}

void Logger::write(const std::string& line)
{
    if (!file_.is_open()) return;
    std::lock_guard<std::mutex> lock(mut_);
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    std::tm tm_now{};
    localtime_s(&tm_now, &time_t_now);
    char ts[32];
    std::strftime(ts, sizeof ts, "[%H:%M:%S] ", &tm_now);
    file_ << ts << line << "\n";
    file_.flush();
}

void Logger::close()
{
    if (file_.is_open()) {
        file_ << "--- MuseSound3DMenu v1.0 shutdown ---\n";
        file_.close();
    }
}

} // namespace ms3dm