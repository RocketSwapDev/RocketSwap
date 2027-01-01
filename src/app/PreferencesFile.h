// Reading and writing of the preferences file. Antivirus and indexing tools can
// hold the file for a moment, so both directions wait for it instead of giving up.
#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>

#include <windows.h>

namespace rs::app {

// Empty when the file is missing or stays unreadable.
inline std::optional<std::string> ReadPreferencesText(const std::filesystem::path& path, int attempts = 10) {
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (attempt) Sleep(50);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) && !ec) return std::nullopt;
        std::ifstream input(path, std::ios::binary);
        if (!input) continue;
        std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        if (!input.bad()) return text;
    }
    return std::nullopt;
}

// Publishes the complete text atomically, because helpers read it at any time.
inline bool WritePreferencesText(const std::filesystem::path& path, const std::string& text, int attempts = 1) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    auto temporary = path;
    temporary += L".tmp";
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (attempt) Sleep(50);
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            output << text;
            output.close();
            if (!output) continue;
        }
        if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    }
    return false;
}

}  // namespace rs::app
