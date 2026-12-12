#include "update/fork_install.h"

#include <array>
#include <fstream>
#include <system_error>

namespace metrozero::update {
namespace fs = std::filesystem;

bool validate_xp_executable(const fs::path& file, std::string* error) {
    auto fail = [&] {
        if (error) *error = "The download is not a Windows XP x86 GUI executable.";
        return false;
    };
    std::ifstream in(file, std::ios::binary);
    std::array<unsigned char, 64> dos{};
    if (!in.read(reinterpret_cast<char*>(dos.data()), dos.size()) || dos[0] != 'M' || dos[1] != 'Z') return fail();
    auto u16 = [](const unsigned char* p) { return unsigned(p[0]) | (unsigned(p[1]) << 8); };
    unsigned offset = unsigned(dos[60]) | (unsigned(dos[61]) << 8) |
                      (unsigned(dos[62]) << 16) | (unsigned(dos[63]) << 24);
    if (offset < dos.size()) return fail();
    in.seekg(offset);
    // PE signature, COFF header, then enough PE32 optional header for Subsystem.
    std::array<unsigned char, 94> pe{};
    if (!in.read(reinterpret_cast<char*>(pe.data()), pe.size())) return fail();
    if (pe[0] != 'P' || pe[1] != 'E' || pe[2] || pe[3] ||
        u16(&pe[4]) != 0x14c || u16(&pe[20]) < 70 || u16(&pe[24]) != 0x10b ||
        u16(&pe[24 + 48]) != 5 || u16(&pe[24 + 50]) != 1 ||
        u16(&pe[24 + 68]) != 2) return fail();
    return true;
}

bool install_xp_update(const fs::path& exe, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    const fs::path target = exe.parent_path() / "MetroZero.exe";
    fs::path staged = target; staged += ".new";
    fs::path old = exe; old += ".old";
    const fs::path ca = exe.parent_path() / "cacert.pem";
    fs::path ca_new = ca; ca_new += ".new";
    fs::path ca_old = ca; ca_old += ".old";
    std::error_code ec;
    if (!validate_xp_executable(staged, error)) return false;
    const bool target_exists = fs::exists(target, ec);
    if (ec) return fail("Couldn't inspect the update destination: " + ec.message());
    if (target_exists && (!fs::equivalent(exe, target, ec) || ec))
        return fail("Another MetroZero.exe already exists in this folder; nothing was installed.");
    if (!fs::is_regular_file(ca_new, ec) || fs::file_size(ca_new, ec) == 0 || ec)
        return fail("The verified certificate bundle is missing; nothing was installed.");
    const bool had_ca = fs::exists(ca, ec);
    if (ec || (had_ca && !fs::is_regular_file(ca, ec)))
        return fail("Couldn't access the current certificate bundle; nothing was installed.");
    // Do not recursively delete anything. Locked backups must stop the update.
    fs::remove(old, ec);
    if (ec) return fail("Couldn't remove the previous executable backup: " + ec.message());
    fs::remove(ca_old, ec);
    if (ec) return fail("Couldn't remove the previous certificate backup: " + ec.message());
    fs::rename(exe, old, ec);
    if (ec) return fail("Couldn't move the current executable aside: " + ec.message());
    bool moved_ca = false;
    bool installed_ca = false;
    auto rollback = [&](const std::string& message) {
        std::string detail;
        auto record = [&] { if (ec) detail += " Rollback error: " + ec.message(); };
        if (installed_ca) { fs::rename(ca, ca_new, ec); record(); }
        if (moved_ca) { fs::rename(ca_old, ca, ec); record(); }
        fs::rename(old, exe, ec); record();
        return fail(message + detail);
    };
    if (had_ca) {
        fs::rename(ca, ca_old, ec);
        if (ec) return rollback("Couldn't back up the certificate bundle: " + ec.message());
        moved_ca = true;
    }
    fs::rename(ca_new, ca, ec);
    if (ec) return rollback("Couldn't install the new certificate bundle: " + ec.message());
    installed_ca = true;
    fs::rename(staged, target, ec);
    if (ec) return rollback("Couldn't install the new executable: " + ec.message());
    return true;
}

}  // namespace metrozero::update
