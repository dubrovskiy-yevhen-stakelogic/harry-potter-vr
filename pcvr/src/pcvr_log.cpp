#include "pcvr_log.h"

#include <android/log.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace {
std::mutex g_mutex;
std::FILE* g_file = nullptr;
bool g_console = false;
const auto g_start = std::chrono::steady_clock::now();
}  // namespace

namespace hpvr::pcvr {

void OpenLog(const std::filesystem::path& path, bool console) {
    std::lock_guard lock(g_mutex);
    g_console = console;
    if (g_file != nullptr) std::fclose(g_file);
    g_file = _wfopen(path.c_str(), L"w");
}

void CloseLog() {
    std::lock_guard lock(g_mutex);
    if (g_file != nullptr) std::fclose(g_file);
    g_file = nullptr;
}

}  // namespace hpvr::pcvr

extern "C" int __android_log_print(int priority, const char* tag, const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    const int length = std::vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    std::vector<char> message(length > 0 ? static_cast<std::size_t>(length) + 1 : 1, '\0');
    if (length > 0) std::vsnprintf(message.data(), message.size(), format, args);
    va_end(args);

    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    const char level = priority >= ANDROID_LOG_ERROR ? 'E' : priority >= ANDROID_LOG_WARN ? 'W' : 'I';
    char prefix[96];
    std::snprintf(prefix, sizeof(prefix), "%10.3f %c %s: ", seconds, level, tag != nullptr ? tag : "HPVR");
    std::string line = std::string(prefix) + message.data() + "\n";

    std::lock_guard lock(g_mutex);
    if (g_file != nullptr) {
        std::fputs(line.c_str(), g_file);
        std::fflush(g_file);
    }
    if (g_console) std::fputs(line.c_str(), stderr);
    OutputDebugStringA(line.c_str());
    return length;
}
