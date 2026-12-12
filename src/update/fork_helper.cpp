#include "update/fork_helper.h"

#include "update/fork_install.h"
#include "update/sha256.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace metrozero::update {
namespace fs = std::filesystem;

namespace {
int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
bool valid_hash(const std::string& s) {
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) { return hex_digit(c) >= 0; });
}
#if defined(_WIN32)
fs::path module_path() {
    std::wstring buffer(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (!n || n >= buffer.size()) return {};
    buffer.resize(n);
    return fs::path(buffer);
}
std::wstring wide(const std::string& text) {
    if (text.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (!n) return L"MetroZero update failed.";
    std::wstring result(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), n);
    return result;
}
int report_failure(const fs::path& dir, const std::string& message) {
    // Leave staged files/backups for recovery. Do not start the app's cleanup path.
    if (!dir.empty()) {
        std::ofstream log(dir / "MetroZero-update-error.txt", std::ios::binary);
        log << message << '\n';
    }
    MessageBoxW(nullptr, wide(message).c_str(), L"MetroZero update", MB_OK | MB_ICONERROR);
    return 1;
}
bool verify_staged(const fs::path& dir, const std::string& exe_hash, const std::string& ca_hash) {
    return valid_hash(exe_hash) && valid_hash(ca_hash) &&
           sha256_file_hex(dir / "MetroZero.exe.new") == exe_hash &&
           sha256_file_hex(dir / "cacert.pem.new") == ca_hash;
}
#endif
}  // namespace

std::string encode_helper_filename(const std::string& filename) {
    constexpr char hex[] = "0123456789abcdef";
    std::string encoded;
    for (unsigned char c : filename) {
        encoded += hex[c >> 4];
        encoded += hex[c & 15];
    }
    return encoded;
}

bool parse_xp_helper_request(const std::vector<std::string>& args, XPHelperRequest* request,
                             std::string* error) {
    auto fail = [&] {
        if (error) *error = "Invalid MetroZero update-helper arguments.";
        return false;
    };
    if (!request || args.size() != 5 || args[0].empty() || args[1].empty() ||
        args[1].size() > 2048 || args[1].size() % 2 ||
        !valid_hash(args[2]) || !valid_hash(args[3]) || (args[4] != "0" && args[4] != "1")) return fail();
    XPHelperRequest parsed;
    for (char c : args[0]) {
        if (c < '0' || c > '9') return fail();
        const auto digit = static_cast<unsigned>(c - '0');
        if (parsed.parent_handle > (std::numeric_limits<std::uintptr_t>::max() - digit) / 10) return fail();
        parsed.parent_handle = parsed.parent_handle * 10 + digit;
    }
    if (!parsed.parent_handle) return fail();
    for (size_t i = 0; i < args[1].size(); i += 2) {
        const int hi = hex_digit(args[1][i]), lo = hex_digit(args[1][i + 1]);
        if (hi < 0 || lo < 0) return fail();
        const unsigned char c = static_cast<unsigned char>((hi << 4) | lo);
        // Only a basename in the helper's own folder, never paths or shell syntax.
        if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '"' || c == '<' || c == '>' || c == '|' || c == '?' || c == '*') return fail();
        parsed.filename += static_cast<char>(c);
    }
    if (parsed.filename.size() < 5) return fail();
    std::string extension = parsed.filename.substr(parsed.filename.size() - 4);
    for (char& c : extension) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (extension != ".exe" || parsed.filename == ".metrozero-update-helper.exe") return fail();
    parsed.exe_sha256 = args[2];
    parsed.ca_sha256 = args[3];
    parsed.restart = args[4] == "1";
    *request = std::move(parsed);
    return true;
}

bool schedule_xp_update(const fs::path& current_exe, const std::string& exe_sha256,
                        const std::string& ca_sha256, bool restart, std::string* error) {
#if defined(_WIN32)
    auto fail = [&](const std::string& message) { if (error) *error = message; return false; };
    const fs::path dir = current_exe.parent_path();
    if (!verify_staged(dir, exe_sha256, ca_sha256) ||
        !validate_xp_executable(dir / "MetroZero.exe.new", error))
        return fail("The staged update failed verification; download it again. Nothing was installed.");
    const fs::path helper = dir / ".metrozero-update-helper.exe";
    if (!CopyFileW(current_exe.c_str(), helper.c_str(), FALSE))
        return fail("Couldn't prepare the update helper (Windows error " + std::to_string(GetLastError()) + "). Nothing was installed.");
    HANDLE parent = nullptr;
    // The child waits on this exact process object, not a potentially reused PID.
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &parent,
                         SYNCHRONIZE, TRUE, 0))
        return fail("Couldn't create the update wait handle. Nothing was installed.");
    const auto name_u8 = current_exe.filename().u8string();
    const std::string name(name_u8.begin(), name_u8.end());
    const std::string payload = std::to_string(reinterpret_cast<std::uintptr_t>(parent)) + " " +
        encode_helper_filename(name) + " " + exe_sha256 + " " + ca_sha256 + (restart ? " 1" : " 0");
    std::wstring command = L"\"" + helper.wstring() + L"\" " + wide(kXPHelperSwitch) + L" " + wide(payload);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const BOOL created = CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, TRUE,
                                       CREATE_NO_WINDOW, nullptr, dir.c_str(), &startup, &process);
    const DWORD code = created ? ERROR_SUCCESS : GetLastError();
    CloseHandle(parent);
    if (!created) return fail("Couldn't start the update helper (Windows error " + std::to_string(code) + "). Nothing was installed.");
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
#else
    (void)current_exe; (void)exe_sha256; (void)ca_sha256; (void)restart;
    if (error) *error = "In-app installation is only available on Windows XP x86.";
    return false;
#endif
}

int run_xp_update_helper(int argc, char** argv) {
    if (argc < 2 || std::string(argv[1]) != kXPHelperSwitch) return -1;
#if defined(_WIN32)
    const fs::path module = module_path();
    const fs::path dir = module.parent_path();
    XPHelperRequest request;
    std::string error;
    std::vector<std::string> args;
    for (int i = 2; i < argc; ++i) args.emplace_back(argv[i]);
    if (module.filename() != L".metrozero-update-helper.exe" ||
        !parse_xp_helper_request(args, &request, &error))
        return report_failure(dir, "Invalid MetroZero update helper invocation. Nothing was installed.");
    HANDLE parent = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(request.parent_handle));
    const DWORD wait = WaitForSingleObject(parent, 120000);
    CloseHandle(parent);
    if (wait != WAIT_OBJECT_0)
        return report_failure(dir, "MetroZero did not exit within two minutes, or its wait handle was invalid. Nothing was installed.");
    const fs::path original = dir / fs::path(std::u8string(request.filename.begin(), request.filename.end()));
    // Antivirus scanners can briefly retain locks after process exit. Bounded retries,
    // with a fresh checksum check every time and no retry after rollback failure.
    for (int attempt = 0; attempt < 60; ++attempt) {
        if (!verify_staged(dir, request.exe_sha256, request.ca_sha256))
            return report_failure(dir, "The staged update changed or is missing. Nothing was installed.");
        if (install_xp_update(original, &error)) {
            std::error_code cleanup;
            fs::remove(dir / "MetroZero-update-error.txt", cleanup);
            if (!request.restart) return 0;
            const fs::path target = dir / "MetroZero.exe";
            std::wstring command = L"\"" + target.wstring() + L"\"";
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION process{};
            if (!CreateProcessW(target.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                                nullptr, dir.c_str(), &startup, &process))
                return report_failure(dir, "The update was installed, but couldn't restart. Open MetroZero.exe manually.");
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            return 0;
        }
        if (error.find("Rollback error:") != std::string::npos) break;
        if (attempt < 59) Sleep(500);
    }
    return report_failure(dir, "Couldn't finish the MetroZero update: " + error +
                          " Backups and staged files were left in the program folder for recovery.");
#else
    return 1;
#endif
}

}  // namespace metrozero::update
