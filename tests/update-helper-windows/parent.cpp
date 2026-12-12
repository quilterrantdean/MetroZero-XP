// Test-only application: uses the production helper but no SDL, ROM or game data.
#include "update/fork_helper.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    const int helper = metrozero::update::run_xp_update_helper(argc, argv);
    if (helper >= 0) return helper;
    std::wstring path(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!size || size >= path.size()) return 2;
    path.resize(size);
    const std::filesystem::path exe(path);
    if (argc == 1) {
        // The helper must restart the canonical exe from this same folder.
        std::ofstream(exe.parent_path() / "restarted.txt") << exe.filename().string();
        return 0;
    }
    if (argc != 5 || std::string(argv[1]) != "--parent") return 3;
    std::string error;
    if (!metrozero::update::schedule_xp_update(exe, argv[2], argv[3], std::string(argv[4]) == "1", &error)) {
        std::ofstream(exe.parent_path() / "schedule-error.txt") << error;
        return 4;
    }
    // Keep the image locked after scheduling. Neither installed file may change yet.
    Sleep(1500);
    if (!std::filesystem::exists(exe) || std::filesystem::exists(exe.parent_path() / "MetroZero.exe.old")) return 5;
    return 0;
}
