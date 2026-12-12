#pragma once

#include "update/update_core.h"

namespace metrozero::update {

// The fork publishes the XP executable, CA bundle and checksums for in-app updates,
// plus a ZIP of the same files for manual downloads.
inline constexpr const char* kForkRepo = "quilterrantdean/MetroZero-XP";
inline constexpr const char* kForkFeed =
    "https://api.github.com/repos/quilterrantdean/MetroZero-XP/releases/latest";
inline constexpr const char* kForkReleasesPage =
    "https://github.com/quilterrantdean/MetroZero-XP/releases/latest";
// '-xp' identifies the distribution, not a prerelease: 1.6.1-xp == 1.6.1.
// Preserve real prerelease labels (e.g. 1.7.0-rc.1-xp remains 1.7.0-rc.1).
inline std::optional<Version> parse_fork_version(const std::string& text) {
    auto version = parse_version(text);
    if (!version) return version;
    if (version->pre == "xp") version->pre.clear();
    else if (version->pre.size() > 3 &&
             version->pre.compare(version->pre.size() - 3, 3, "-xp") == 0)
        version->pre.resize(version->pre.size() - 3);
    return version;
}

inline const Asset* pick_fork_asset(const Release& release, Platform platform) {
    if (platform != Platform::Windows) return nullptr;
    auto version = parse_fork_version(release.tag);
    if (!version) return nullptr;
    // Stable public name. Exact legacy XP names remain readable for old releases;
    // never fall back to an upstream x64 executable.
    if (const Asset* asset = release.find("MetroZero.exe")) return asset;
    return release.find("MetroZero-" + to_string(*version) + "-Windows-XP-x86-Prescott.exe");
}

}  // namespace metrozero::update
