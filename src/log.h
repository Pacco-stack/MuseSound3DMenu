#pragma once
#include <string>
#include <mutex>
#include <fstream>

namespace ms3dm {
class Logger {
public:
    void open(const std::wstring& dll_dir);
    void write(const std::string& line);
    void close();
private:
    std::ofstream file_;
    std::mutex mut_;
};
}