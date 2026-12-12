#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace metrozero::update {

inline constexpr const char* kXPHelperSwitch = "--metrozero-apply-update";

// ASCII-only child-process protocol; hex encoding preserves Unicode/space-containing names.
struct XPHelperRequest {
    std::uint64_t parent_handle = 0;
    std::string filename, exe_sha256, ca_sha256;
    bool restart = true;
};
std::string encode_helper_filename(const std::string& filename);
bool parse_xp_helper_request(const std::vector<std::string>& args, XPHelperRequest* request,
                             std::string* error);

// Copies the current binary to a temporary helper and starts it with an inherited
// SYNCHRONIZE handle. No installed file is changed until the parent has exited.
bool schedule_xp_update(const std::filesystem::path& current_exe, const std::string& exe_sha256,
                        const std::string& ca_sha256, bool restart, std::string* error);
// Call before console attachment, SDL initialization, settings or startup cleanup.
// Returns -1 for ordinary startup, otherwise the helper's exit code.
int run_xp_update_helper(int argc, char** argv);

}  // namespace metrozero::update
