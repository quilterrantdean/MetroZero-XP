#pragma once

#include <filesystem>
#include <string>

namespace metrozero::update {

// Reject x64, non-GUI and post-XP binaries before staging or installation.
bool validate_xp_executable(const std::filesystem::path& file, std::string* error);
// Swap <exe>.new and cacert.pem.new into place together, with rollback on failure.
// Files are staged beside the running exe; Windows permits renaming the running image.
bool install_xp_update(const std::filesystem::path& exe, std::string* error);

}  // namespace metrozero::update
