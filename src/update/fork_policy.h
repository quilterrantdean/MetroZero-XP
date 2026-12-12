#pragma once

#include "update/update_core.h"

namespace metrozero::update {

// XP releases are ZIP bundles containing the exe, cacert.pem and checksums.
// They must be installed manually so the certificate bundle stays in sync.
inline constexpr const char* kForkRepo = "quilterrantdean/MetroZero-XP";
inline constexpr const char* kForkFeed =
    "https://api.github.com/repos/quilterrantdean/MetroZero-XP/releases/latest";
inline constexpr const char* kForkReleasesPage =
    "https://github.com/quilterrantdean/MetroZero-XP/releases/latest";
inline constexpr const char* kForkInstallNote =
    "Download the Windows XP ZIP from this fork's release page and extract it manually. "
    "Keep the executable and cacert.pem from the same package together.";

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
    // Exact naming prevents offering an upstream x64 executable or an unrelated ZIP.
    return release.find("MetroZero-" + to_string(*version) + "-Windows-XP-x86-Prescott.zip");
}

}  // namespace metrozero::update
