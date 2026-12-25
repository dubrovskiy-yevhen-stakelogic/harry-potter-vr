#pragma once

#include <filesystem>

namespace hpvr::pcvr {

// __android_log_print output goes to this file (and stderr when console is set).
void OpenLog(const std::filesystem::path& path, bool console);
void CloseLog();

}  // namespace hpvr::pcvr
