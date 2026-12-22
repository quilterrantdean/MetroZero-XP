// Updater logic: versions, release JSON, asset choice, SHA256SUMS.txt, SHA-256 and zip unpacking.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "update/sha256.h"
#include "update/fork_policy.h"
#include "update/fork_install.h"
#include "update/fork_helper.h"
#include "update/update_core.h"

namespace fs = std::filesystem;
using namespace metrozero;
using namespace metrozero::update;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

static int cmp(const char* a, const char* b) { return compare_versions(*parse_version(a), *parse_version(b)); }

static std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

int main() {
    // SHA-256 test vectors (FIPS 180-2).
    CHECK(sha256_hex("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256_hex("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    {
        const char* m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        CHECK(sha256_hex(m, 56) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
        std::string million(1000000, 'a');
        CHECK(sha256_hex(million.data(), million.size()) ==
              "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
        Sha256 s;  // incremental, odd chunk sizes
        for (size_t i = 0; i < million.size(); i += 777) s.update(million.data() + i, std::min<size_t>(777, million.size() - i));
        (void)s.finish();
    }

    // Versions.
    CHECK(parse_version("v1.2.3").has_value());
    CHECK(to_string(*parse_version("v1.2.3")) == "1.2.3");
    CHECK(to_string(*parse_version("2")) == "2.0.0");
    CHECK(to_string(*parse_version("1.4")) == "1.4.0");
    CHECK(to_string(*parse_version("1.0.0-rc.1+build5")) == "1.0.0-rc.1");
    CHECK(!parse_version("latest").has_value());
    CHECK(!parse_version("").has_value());
    CHECK(cmp("1.0.0", "0.1.0") > 0);
    CHECK(cmp("v0.1.0", "0.1.0") == 0);
    CHECK(cmp("0.10.0", "0.9.9") > 0);
    CHECK(cmp("1.0.0-rc.1", "1.0.0") < 0);
    CHECK(cmp("1.0.0", "1.0.0-rc.1") > 0);
    CHECK(cmp("1.0.1-beta", "1.0.0") > 0);

    // Fork update policy: release source, distribution suffix and XP executable selection.
    CHECK(std::string(kForkRepo) == "quilterrantdean/MetroZero-XP");
    CHECK(std::string(kForkFeed) == "https://api.github.com/repos/quilterrantdean/MetroZero-XP/releases/latest");
    CHECK(std::string(kForkReleasesPage) == "https://github.com/quilterrantdean/MetroZero-XP/releases/latest");
    CHECK(compare_versions(*parse_fork_version("v1.6.1-xp"), *parse_fork_version("1.6.1")) == 0);
    CHECK(compare_versions(*parse_fork_version("v1.6.2-xp"), *parse_fork_version("1.6.1")) > 0);
    CHECK(compare_versions(*parse_fork_version("v1.5.0-xp"), *parse_fork_version("1.6.1")) < 0);
    CHECK(compare_versions(*parse_fork_version("v1.7.0-rc.1-xp"), *parse_fork_version("1.7.0")) < 0);
    CHECK(to_string(*parse_fork_version("v1.6.1-xp+build5")) == "1.6.1");
    CHECK(!parse_fork_version("invalid"));
    Release fork_release;
    fork_release.tag = "v1.6.1-xp";
    fork_release.assets = {
        {"MetroZero-1.6.1-Windows-x64.exe", "https://example.invalid/x64", 1, ""},
        {"MetroZero-1.6.1-Windows-XP-x86-Prescott.exe", "https://example.invalid/xp", 2, ""},
    };
    const Asset* xp = pick_fork_asset(fork_release, Platform::Windows);
    CHECK(xp && xp->name == "MetroZero-1.6.1-Windows-XP-x86-Prescott.exe");
    CHECK(pick_fork_asset(fork_release, Platform::LinuxX64) == nullptr);
    fork_release.assets.pop_back();
    CHECK(pick_fork_asset(fork_release, Platform::Windows) == nullptr);
    fork_release.tag = "invalid";
    CHECK(pick_fork_asset(fork_release, Platform::Windows) == nullptr);

    // Stable public asset name wins; exact historical XP names remain readable.
    fork_release.tag = "v1.6.1-xp";
    fork_release.assets.push_back({"MetroZero.exe", "https://example.invalid/stable", 3, ""});
    CHECK(pick_fork_asset(fork_release, Platform::Windows)->name == "MetroZero.exe");

    // Helper protocol never puts paths/Unicode/shell characters into a shell command.
    const std::string hash(64, 'a');
    XPHelperRequest helper_request;
    std::vector<std::string> helper_args = {"123", encode_helper_filename("old versão & test.exe"), hash, hash, "1"};
    std::string helper_error;
    CHECK(parse_xp_helper_request(helper_args, &helper_request, &helper_error));
    CHECK(helper_request.filename == "old versão & test.exe" && helper_request.parent_handle == 123 && helper_request.restart);
    helper_args[4] = "0";
    CHECK(parse_xp_helper_request(helper_args, &helper_request, &helper_error) && !helper_request.restart);
    for (const std::string bad_name : {"../MetroZero.exe", "C:\\MetroZero.exe", "sub/MetroZero.exe", ".metrozero-update-helper.exe", "wrong.txt"}) {
        auto bad = helper_args;
        bad[1] = encode_helper_filename(bad_name);
        CHECK(!parse_xp_helper_request(bad, &helper_request, &helper_error));
    }
    for (const std::string bad_handle : {"0", "-1", "123abc", "184467440737095516160"}) {
        auto bad = helper_args;
        bad[0] = bad_handle;
        CHECK(!parse_xp_helper_request(bad, &helper_request, &helper_error));
    }
    auto bad_helper = helper_args;
    bad_helper[2] = "not a checksum";
    CHECK(!parse_xp_helper_request(bad_helper, &helper_request, &helper_error));
    bad_helper = helper_args;
    bad_helper[1] = "zz";
    CHECK(!parse_xp_helper_request(bad_helper, &helper_request, &helper_error));

    // Release JSON (shape of GitHub's /releases/latest).
    const char* json = R"({
      "url": "https://api.github.com/repos/sweatyeggs69/MetroZero/releases/1",
      "html_url": "https://github.com/sweatyeggs69/MetroZero/releases/tag/v1.2.0",
      "tag_name": "v1.2.0", "name": "MetroZero 1.2.0", "draft": false, "prerelease": false,
      "body": "## What's Changed\r\n* Faster é \"saves\" by @sweatyeggs69 in https://github.com/sweatyeggs69/MetroZero/pull/12\r\n\r\n**Full Changelog**: https://github.com/sweatyeggs69/MetroZero/compare/v1.1.0...v1.2.0🌟",
      "assets": [
        {"name": "MetroZero-1.2.0-macOS.dmg", "size": 4000000, "digest": "sha256:ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef0123456789",
         "browser_download_url": "https://github.com/sweatyeggs69/MetroZero/releases/download/v1.2.0/MetroZero-1.2.0-macOS.dmg"},
        {"name": "MetroZero-1.2.0-Windows-x64.exe", "size": 3000000, "digest": null,
         "browser_download_url": "https://github.com/sweatyeggs69/MetroZero/releases/download/v1.2.0/MetroZero-1.2.0-Windows-x64.exe"},
        {"name": "MetroZero-1.2.0-Linux-x64.AppImage", "size": 5000000, "uploader": {"login": "github-actions[bot]", "id": 41898282},
         "browser_download_url": "https://github.com/sweatyeggs69/MetroZero/releases/download/v1.2.0/MetroZero-1.2.0-Linux-x64.AppImage"},
        {"name": "SHA256SUMS.txt", "size": 300,
         "browser_download_url": "https://github.com/sweatyeggs69/MetroZero/releases/download/v1.2.0/SHA256SUMS.txt"}
      ], "reactions": {"+1": 2}, "mentions_count": 1.5e1
    })";
    std::string err;
    auto rel = parse_release_json(json, &err);
    CHECK(rel.has_value());
    if (rel) {
        CHECK(rel->tag == "v1.2.0");
        CHECK(rel->assets.size() == 4);
        CHECK(rel->notes.find("Faster \xc3\xa9 \"saves\"") != std::string::npos);
        CHECK(rel->notes.find("\xf0\x9f\x8c\x9f") != std::string::npos);  // surrogate pair -> U+1F31F
        const Asset* mac = pick_asset(*rel, Platform::MacOS);
        CHECK(mac && mac->name == "MetroZero-1.2.0-macOS.dmg" && mac->size == 4000000);
        CHECK(mac && mac->sha256 == "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789");
        const Asset* win = pick_asset(*rel, Platform::Windows);
        CHECK(win && win->name == "MetroZero-1.2.0-Windows-x64.exe" && win->sha256.empty());
        const Asset* lin = pick_asset(*rel, Platform::LinuxX64);
        CHECK(lin && lin->name == "MetroZero-1.2.0-Linux-x64.AppImage");
        CHECK(pick_asset(*rel, Platform::Other) == nullptr);
        CHECK(rel->find("SHA256SUMS.txt") != nullptr);

        auto notes = format_notes(rel->notes);
        CHECK(notes.size() >= 3);
        if (notes.size() >= 3) {
            CHECK(notes[0].kind == NoteLine::Heading && notes[0].text == "What's Changed");
            CHECK(notes[1].kind == NoteLine::Bullet);
            CHECK(notes[1].text.find("in #12") != std::string::npos);
            CHECK(notes.back().text.rfind("Full Changelog:", 0) == 0);
        }
    }
    CHECK(!parse_release_json(R"({"message": "Not Found", "documentation_url": "x"})", &err));
    CHECK(err == "No releases have been published yet.");
    CHECK(!parse_release_json("<html>rate limited</html>", &err));
    CHECK(!parse_release_json(R"({"tag_name": "v1", )", &err));
    CHECK(asset_name(Platform::Windows) == "MetroZero-Windows-x64.exe");
    CHECK(asset_name(Platform::MacOS) == "MetroZero-macOS.dmg");
    CHECK(asset_name(Platform::LinuxX64) == "MetroZero-Linux-x64.AppImage");
    CHECK(asset_name(Platform::Other).empty());
    // Current releases name files without the version; the plain name wins over a versioned one.
    {
        Release plain;
        plain.tag = "v1.3.0";
        plain.assets.push_back({"MetroZero-1.3.0-Windows-x64.exe", "https://example.invalid/old", 1, ""});
        plain.assets.push_back({"MetroZero-Windows-x64.exe", "https://example.invalid/new", 2, ""});
        plain.assets.push_back({"MetroZero-Linux-x64.AppImage", "https://example.invalid/lin", 3, ""});
        const Asset* w = pick_asset(plain, Platform::Windows);
        CHECK(w && w->name == "MetroZero-Windows-x64.exe");
        const Asset* l = pick_asset(plain, Platform::LinuxX64);
        CHECK(l && l->name == "MetroZero-Linux-x64.AppImage");
        CHECK(pick_asset(plain, Platform::MacOS) == nullptr);
    }

    // SHA256SUMS.txt (sha256sum output, plus variations).
    std::string sums =
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855  MetroZero-1.2.0-macOS.dmg\n"
        "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD *MetroZero-1.2.0-Windows-x64.exe\r\n"
        "nothex  MetroZero-1.2.0-Linux-x64.AppImage\n"
        "248d6a61d20638b8e5c0262693c3d0f4ad1c8b80a4da07ec7e15e0f47b3f5f59  ./MetroZero-1.2.0-Linux-x64.AppImage";
    CHECK(checksum_for(sums, "MetroZero-1.2.0-macOS.dmg") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(checksum_for(sums, "MetroZero-1.2.0-Windows-x64.exe") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(checksum_for(sums, "MetroZero-1.2.0-Linux-x64.AppImage") == "248d6a61d20638b8e5c0262693c3d0f4ad1c8b80a4da07ec7e15e0f47b3f5f59");
    CHECK(checksum_for(sums, "MetroZero-1.2.0-macOS.dm").empty());
    CHECK(checksum_for(sums, "missing").empty());

    // XP executable validation and paired exe/CA installation (no SDL or Win32 required).
    {
        fs::path dir = fs::temp_directory_path() / "metrozero_xp_install_test";
        std::error_code cleanup;
        fs::remove_all(dir, cleanup);
        fs::create_directories(dir);
        const fs::path exe = dir / "MetroZero.exe";
        const fs::path staged = dir / "MetroZero.exe.new";
        const fs::path ca = dir / "cacert.pem";
        const fs::path ca_new = dir / "cacert.pem.new";
        auto write = [](const fs::path& file, const std::string& bytes) {
            std::ofstream out(file, std::ios::binary);
            out.write(bytes.data(), bytes.size());
        };
        // Synthetic PE header, not a runnable program or game-derived content.
        std::string pe(158, '\0');
        pe[0] = 'M'; pe[1] = 'Z'; pe[60] = 64;
        pe[64] = 'P'; pe[65] = 'E';
        pe[68] = '\x4c'; pe[69] = '\x01'; // i386
        pe[84] = 70; // optional-header size
        pe[88] = '\x0b'; pe[89] = '\x01'; // PE32
        pe[136] = 5; pe[138] = 1; // subsystem 5.1
        pe[156] = 2; // GUI
        write(staged, pe);
        CHECK(validate_xp_executable(staged, &err));
        for (size_t offset : {size_t(0), size_t(64), size_t(68), size_t(88), size_t(136), size_t(138), size_t(156)}) {
            std::string bad = pe;
            bad[offset] = '\x7f';
            write(staged, bad);
            CHECK(!validate_xp_executable(staged, &err));
        }
        write(staged, "MZ");
        CHECK(!validate_xp_executable(staged, &err));
        write(exe, "old executable");
        write(ca, "old CA");
        write(staged, pe);
        CHECK(!install_xp_update(exe, &err)); // missing CA stage: neither installed file changes
        CHECK(read(exe) == "old executable" && read(ca) == "old CA");
        write(ca_new, "new CA");
        CHECK(install_xp_update(exe, &err));
        CHECK(read(exe) == pe && read(ca) == "new CA");
        CHECK(read(dir / "MetroZero.exe.old") == "old executable");
        CHECK(read(dir / "cacert.pem.old") == "old CA");
        CHECK(!fs::exists(staged) && !fs::exists(ca_new));
        // A locked/non-removable backup must not damage the installed files.
        fs::remove(dir / "cacert.pem.old");
        fs::create_directory(dir / "cacert.pem.old");
        write(dir / "cacert.pem.old" / "occupied", "keep");
        write(staged, pe);
        write(ca_new, "next CA");
        CHECK(!install_xp_update(exe, &err));
        CHECK(read(exe) == pe && read(ca) == "new CA");
        fs::remove_all(dir / "cacert.pem.old");
        // Migration from a versioned executable to the stable installed name.
        fs::remove(dir / "MetroZero.exe.old");
        const fs::path legacy = dir / "MetroZero-1.6.1-Windows-XP-x86-Prescott.exe";
        fs::rename(exe, legacy);
        CHECK(install_xp_update(legacy, &err));
        CHECK(read(exe) == pe && read(ca) == "next CA");
        CHECK(!fs::exists(legacy) && fs::exists(fs::path(legacy.string() + ".old")));
        // Never overwrite a different pre-existing canonical executable.
        write(legacy, "another old exe");
        write(staged, pe);
        write(ca_new, "future CA");
        CHECK(!install_xp_update(legacy, &err));
        CHECK(read(legacy) == "another old exe" && read(exe) == pe && read(ca) == "next CA");
        fs::remove_all(dir, cleanup);
    }

    // Zip unpacking (the Windows release zip is made by `cmake -E tar --format=zip`).
    fs::path data = METROZERO_TEST_DATA;
    fs::path out = fs::temp_directory_path() / "metrozero_update_test";
    std::error_code ec;
    fs::remove_all(out, ec);
    if (zip_supported()) {
        CHECK(extract_zip(data / "update-deflate.zip", out / "a", &err));
        CHECK(read(out / "a" / "MetroZero" / "MetroZero.exe") == "MetroZero test file\n");
        std::string big = read(out / "a" / "MetroZero" / "licenses" / "big.txt");
        CHECK(big.size() == 55000 && big.rfind("Metroid ", 0) == 0);
    } else {
        std::printf("zlib not available: skipping the deflate zip check\n");
    }
    CHECK(extract_zip(data / "update-stored.zip", out / "b", &err));
    CHECK(read(out / "b" / "MetroZero" / "MetroZero.exe") == "stored entry\n");
    CHECK(!extract_zip(data / "update-unsafe.zip", out / "c", &err));
    CHECK(!fs::exists(out / "evil.txt"));
    CHECK(!extract_zip(data / "missing.zip", out / "d", &err));
    fs::remove_all(out, ec);

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("update tests passed\n");
    return 0;
}
