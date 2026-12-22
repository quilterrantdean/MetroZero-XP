#include "update/updater.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <vector>

#include "update/http.h"
#include "update/fork_policy.h"
#include "update/fork_install.h"
#include "update/fork_helper.h"
#include "update/sha256.h"
#include "app/i18n.h"
#include "update/update_core.h"

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace metrozero::update {
namespace fs = std::filesystem;
using i18n::tr;
using i18n::trf;

namespace {

constexpr const char* kRepo = kForkRepo;
constexpr const char* kBundleId = "tech.mcclain.metrozero";

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
}

[[maybe_unused]] std::string u8(const fs::path& p) {
    auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

bool is_local_test_feed(const std::string& url) {
    return url.rfind("http://127.0.0.1", 0) == 0 || url.rfind("http://localhost", 0) == 0;
}

[[maybe_unused]] fs::path running_executable() {
#if defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof buf;
    if (_NSGetExecutablePath(buf, &size) != 0) return {};
    std::error_code ec;
    fs::path p = fs::canonical(buf, ec);
    return ec ? fs::path(buf) : p;
#elif defined(_WIN32)
    std::wstring buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    if (n == 0 || n >= buf.size()) return {};
    buf.resize(n);
    return fs::path(buf);
#else
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec);
#endif
}

// Where this copy of MetroZero lives and where the new version is staged before the swap.
struct Plan {
    bool ok = false;
    std::string reason;  // user-facing, when !ok
    fs::path target;     // MetroZero.app / MetroZero.exe / the .AppImage file
    fs::path dir;        // its folder
    fs::path stage;      // staged new version, in the same folder (so the swap is a rename)
};

Plan make_plan() {
    Plan p;
#if defined(_WIN32)
    p.target = running_executable();
    if (p.target.empty()) {
        p.reason = tr("Couldn't find the running executable.");
        return p;
    }
    p.dir = p.target.parent_path();
    p.stage = p.dir / "MetroZero.exe.new";
    // Stage and rename on the same filesystem. A read-only folder still gets notifications.
    const fs::path probe = p.dir / (".metrozero-write-test-" + std::to_string(SDL_GetTicksNS()));
    std::error_code ec;
    if (!fs::create_directory(probe, ec) || ec) {
        p.reason = tr("MetroZero can't write to its folder, so it can't install updates there.");
        return p;
    }
    fs::remove(probe, ec);
    p.ok = true;
#else
    p.reason = tr("This fork publishes Windows XP x86 builds only.");
#endif
    return p;
}

fs::path work_dir() {
    std::error_code ec;
    fs::path t = fs::temp_directory_path(ec);
    if (ec) t = ".";
    return t / "metrozero-update";
}

#if defined(__APPLE__)
// Runs a command and waits. Returns the exit code (-1 if it couldn't start).
int run_command(const std::vector<std::string>& argv, std::string* output) {
    std::vector<const char*> args;
    for (const auto& a : argv) args.push_back(a.c_str());
    args.push_back(nullptr);
    SDL_Process* proc = SDL_CreateProcess(args.data(), true);
    if (!proc) return -1;
    size_t n = 0;
    int code = -1;
    void* out = SDL_ReadProcess(proc, &n, &code);
    if (output) *output = out ? std::string(static_cast<const char*>(out), n) : std::string();
    SDL_free(out);
    SDL_DestroyProcess(proc);
    return code;
}

std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}
#endif

}  // namespace

struct Updater::Shared {
    mutable std::mutex mutex;
    Status status;
    std::atomic<bool> cancel{false};
    std::atomic<bool> busy{false};
    Plan plan;
    std::string feed;
    bool trusted_feed = true;  // the real GitHub feed: downloads must come from this repo's releases
    // From the last check:
    std::string asset_url, sums_url, asset_digest, ca_url;
    std::string verified_exe_sha256, verified_ca_sha256;
    // Prepared by download():

    template <class F> void update(F&& f) {
        std::lock_guard<std::mutex> lock(mutex);
        f(status);
        ++status.serial;
    }
    void fail(const std::string& why) {
        update([&](Status& s) {
            s.state = State::Failed;
            s.message = why;
            s.progress = -1;
        });
    }
    HttpOptions http() const {
        HttpOptions o;
        o.user_agent = "MetroZero/" + status.current + " (updater)";
        o.allow_plain_http = !trusted_feed;
        o.cancel = &cancel;
        return o;
    }
};

std::string Updater::feed_url() {
    std::string over = env("METROZERO_UPDATE_URL");
    if (over == kForkFeed || is_local_test_feed(over)) return over;
    return kForkFeed;
}

std::string Updater::releases_page() { return kForkReleasesPage; }

Updater::Updater(std::string current_version) : s_(std::make_shared<Shared>()) {
    s_->status.current = std::move(current_version);
    s_->feed = feed_url();
    s_->trusted_feed = !is_local_test_feed(s_->feed);
    s_->plan = make_plan();
    s_->status.can_install = s_->plan.ok;
    s_->status.install_note = s_->plan.reason;
}

Updater::~Updater() {
    s_->cancel = true;
    if (!worker_.joinable()) return;
    // Wait a moment for the worker to notice: on macOS/Linux it then stops its curl child, which
    // would otherwise keep running (and downloading) in the background after the app has quit.
    const Uint64 until = SDL_GetTicks() + 3000;
    while (s_->busy && SDL_GetTicks() < until) SDL_Delay(10);
    // Still stuck in a network call: don't hold up quitting. The worker only uses the shared
    // state, which it keeps alive, and the process exits without waiting for it.
    if (s_->busy) worker_.detach();
    else worker_.join();
}

Status Updater::status() const {
    std::lock_guard<std::mutex> lock(s_->mutex);
    return s_->status;
}

bool Updater::busy() const { return s_->busy; }

void Updater::start(void (*job)(const std::shared_ptr<Shared>&)) {
    if (s_->busy.exchange(true)) return;
    if (worker_.joinable()) worker_.join();
    s_->cancel = false;
    std::shared_ptr<Shared> s = s_;
    worker_ = std::thread([s, job] {
        job(s);
        s->busy = false;
    });
}

void Updater::cancel() { s_->cancel = true; }

void Updater::check(bool manual) {
    {
        std::lock_guard<std::mutex> lock(s_->mutex);
        if (s_->status.state == State::Ready || installed_) return;  // keep the staged update
    }
    s_->update([&](Status& st) { st.manual = manual; });
    start([](const std::shared_ptr<Shared>& s) {
        s->update([](Status& st) {
            st.state = State::Checking;
            st.message.clear();
        });
        std::string body, err;
        int http_status = 0;
        HttpOptions o = s->http();
        o.accept = "application/vnd.github+json";
        o.status_out = &http_status;
        if (!http_get(s->feed, &body, o, &err)) {
            if (http_status == 404) {  // the repository has no release yet
                s->update([](Status& st) {
                    st.state = State::UpToDate;
                    st.latest.clear();
                    st.message = tr("No releases have been published yet.");
                });
                return;
            }
            if (http_status == 403 || http_status == 429)
                err = tr("Couldn't check for updates right now (GitHub is limiting requests). "
                         "MetroZero will try again the next time it opens.");
            else if (http_status >= 500)
                err = tr("Couldn't check for updates right now (GitHub had a problem). Try again later.");
            s->fail(err);
            return;
        }
        auto rel = parse_release_json(body, &err);
        if (!rel) {
            s->fail(err);
            return;
        }
        auto latest = parse_fork_version(rel->tag);
        auto current = parse_fork_version(s->status.current);
        if (!latest || !current) {
            s->fail(trf("Couldn't understand the version number \"{0}\".", rel->tag));
            return;
        }
        bool newer = !rel->draft && !rel->prerelease && compare_versions(*latest, *current) > 0;
        const Asset* asset = pick_fork_asset(*rel, current_platform());
        const Asset* sums = rel->find("SHA256SUMS.txt");
        const Asset* ca = rel->find("cacert.pem");
        std::string bad_url;
        if (s->trusted_feed) {
            std::string prefix = std::string("https://github.com/") + kRepo + "/releases/download/";
            if (asset && asset->url.rfind(prefix, 0) != 0) bad_url = asset->url;
            if (sums && sums->url.rfind(prefix, 0) != 0) bad_url = sums->url;
            if (ca && ca->url.rfind(prefix, 0) != 0) bad_url = ca->url;
        }
        {
            std::lock_guard<std::mutex> lock(s->mutex);
            s->asset_url = asset ? asset->url : std::string();
            s->asset_digest = asset ? asset->sha256 : std::string();
            s->sums_url = sums ? sums->url : std::string();
            s->ca_url = ca ? ca->url : std::string();
        }
        s->update([&](Status& st) {
            st.latest = to_string(*latest);
            st.notes = rel->notes;
            st.page_url = Updater::releases_page();  // Always open this fork, not a feed-provided URL.
            st.asset = asset ? asset->name : std::string();
            st.size = asset ? asset->size : 0;
            st.progress = -1;
            st.message.clear();
            st.state = newer ? State::Available : State::UpToDate;
            if (newer && !asset) st.message = tr("This release has no download for your computer.");
            else if (newer && !sums) st.message = tr("This release has no checksum file, so it can't be installed automatically.");
            else if (newer && !ca) st.message = tr("This release has no certificate bundle, so it cannot be installed automatically.");
            else if (newer && !bad_url.empty()) st.message = tr("This release's download is hosted somewhere unexpected, so it won't be installed automatically.");
        });
    });
}

void Updater::download() {
    {
        std::lock_guard<std::mutex> lock(s_->mutex);
        if (s_->status.state != State::Available && s_->status.state != State::Failed) return;
        if (s_->status.asset.empty() || s_->asset_url.empty() || s_->sums_url.empty() || s_->ca_url.empty() || !s_->plan.ok) return;
        if (s_->trusted_feed) {
            const std::string prefix = std::string("https://github.com/") + kRepo + "/releases/download/";
            if (s_->asset_url.rfind(prefix, 0) != 0 || s_->sums_url.rfind(prefix, 0) != 0 ||
                s_->ca_url.rfind(prefix, 0) != 0) return;
        }
        if (s_->status.state == State::Available && !s_->status.message.empty()) return;
    }
    start([](const std::shared_ptr<Shared>& s) {
        std::string asset_name, asset_url, sums_url, digest, ca_url;
        std::uint64_t size;
        Plan plan;
        {
            std::lock_guard<std::mutex> lock(s->mutex);
            asset_name = s->status.asset;
            asset_url = s->asset_url;
            sums_url = s->sums_url;
            ca_url = s->ca_url;
            digest = s->asset_digest;
            size = s->status.size;
            plan = s->plan;
        }
        s->update([](Status& st) {
            st.state = State::Downloading;
            st.progress = 0;
            st.message.clear();
        });
        std::string err, sums;
        if (!http_get(sums_url, &sums, s->http(), &err)) {
            s->fail(trf("Couldn't download the checksums: {0}", err));
            return;
        }
        std::string expected = checksum_for(sums, asset_name);
        const std::string expected_ca = checksum_for(sums, "cacert.pem");
        if (expected.empty() || expected_ca.empty()) {
            s->fail(tr("The release must list checksums for both the XP executable and cacert.pem."));
            return;
        }

        std::error_code ec;
        fs::path work = work_dir();
        fs::remove_all(work, ec);
        fs::create_directories(work, ec);
#if !defined(__APPLE__)
        fs::path file = plan.stage;  // download straight next to the exe / AppImage (same disk)
#else
        fs::path file = work / asset_name;
#endif
        HttpOptions o = s->http();
        o.expected_size = size;
        o.progress = [s](std::uint64_t done, std::uint64_t total) {
            s->update([&](Status& st) { st.progress = total ? std::min(1.0, double(done) / double(total)) : -1; });
        };
        if (!http_download(asset_url, file, o, &err)) {
            s->fail(err);
            return;
        }

        s->update([](Status& st) {
            st.state = State::Verifying;
            st.progress = -1;
        });
        auto file_size = fs::file_size(file, ec);
        std::string got = sha256_file_hex(file);
        if ((size && !ec && file_size != size) || got != expected || (!digest.empty() && got != digest)) {
            fs::remove(file, ec);
            s->fail(tr("The download didn't match the release's SHA-256 checksum, so it was thrown away. "
                       "Nothing was changed. Try again later."));
            return;
        }

#if defined(__APPLE__)
        fs::path mnt = work / "mnt";
        fs::create_directories(mnt, ec);
        std::string out;
        if (run_command({"/usr/bin/hdiutil", "attach", "-nobrowse", "-readonly", "-noautoopen", "-mountpoint",
                         mnt.string(), file.string()},
                        &out) != 0) {
            s->fail(tr("Couldn't open the downloaded disk image."));
            return;
        }
        fs::path app;
        for (const auto& e : fs::directory_iterator(mnt, ec)) {
            if (e.path().extension() == ".app" &&
                read_text(e.path() / "Contents" / "Info.plist").find(kBundleId) != std::string::npos) {
                app = e.path();
                break;
            }
        }
        bool copied = false;
        if (!app.empty()) {
            fs::remove_all(plan.stage, ec);
            copied = run_command({"/usr/bin/ditto", app.string(), plan.stage.string()}, &out) == 0;
        }
        run_command({"/usr/bin/hdiutil", "detach", mnt.string(), "-force"}, &out);
        fs::remove_all(work, ec);
        if (app.empty()) {
            s->fail(tr("The downloaded disk image doesn't contain MetroZero."));
            return;
        }
        if (!copied || !fs::exists(plan.stage / "Contents" / "MacOS", ec)) {
            fs::remove_all(plan.stage, ec);
            s->fail(tr("Couldn't copy the new version next to the current one."));
            return;
        }
#elif defined(_WIN32)
        if (!validate_xp_executable(file, &err)) {
            fs::remove(file, ec);
            s->fail(err);
            return;
        }
        fs::path ca_stage = plan.dir / "cacert.pem.new";
        // HTTPS still uses the current CA bundle until installation succeeds.
        if (!http_download(ca_url, ca_stage, s->http(), &err)) {
            fs::remove(file, ec);
            fs::remove(ca_stage, ec);
            s->fail(trf("Couldn't download the certificate bundle: {0}", err));
            return;
        }
        if (sha256_file_hex(ca_stage) != expected_ca || fs::file_size(ca_stage, ec) == 0 || ec) {
            fs::remove(file, ec);
            fs::remove(ca_stage, ec);
            s->fail(tr("The certificate bundle did not match its SHA-256 checksum. Nothing was installed."));
            return;
        }
        fs::remove_all(work, ec);
#else
        // AppImage (type 2): an ELF file with "AI\x02" at offset 8.
        {
            char head[11] = {};
            std::ifstream f(file, std::ios::binary);
            f.read(head, sizeof head);
            if (!f || head[0] != 0x7f || head[1] != 'E' || head[2] != 'L' || head[3] != 'F' || head[8] != 'A' ||
                head[9] != 'I' || head[10] != 2) {
                fs::remove(file, ec);
                s->fail(tr("The download isn't an AppImage."));
                return;
            }
        }
        if (chmod(file.c_str(), 0755) != 0) {
            fs::remove(file, ec);
            s->fail(tr("Couldn't make the new AppImage executable."));
            return;
        }
        fs::remove_all(work, ec);
#endif
        if (s->cancel) return;
        {
            std::lock_guard<std::mutex> lock(s->mutex);
            s->verified_exe_sha256 = expected;
            s->verified_ca_sha256 = expected_ca;
        }
        s->update([](Status& st) {
            st.state = State::Ready;
            st.progress = 1;
        });
    });
}

bool Updater::install(std::string* error, bool restart) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    Plan plan;
    std::string exe_hash, ca_hash;
    {
        std::lock_guard<std::mutex> lock(s_->mutex);
        exe_hash = s_->verified_exe_sha256;
        ca_hash = s_->verified_ca_sha256;
        if (s_->status.state != State::Ready) return fail(tr("The update isn't ready yet."));
        plan = s_->plan;
    }
    if (busy()) return fail(tr("The update isn't ready yet."));
    std::error_code ec;
#if defined(__APPLE__)
    fs::path old = plan.dir / ".MetroZero-old.app";
    fs::remove_all(old, ec);
    fs::rename(plan.target, old, ec);
    if (ec) return fail(trf("Couldn't move the current version aside: {0}", ec.message()));
    fs::rename(plan.stage, plan.target, ec);
    if (ec) {
        std::error_code ec2;
        fs::rename(old, plan.target, ec2);
        return fail(trf("Couldn't put the new version in place: {0}", ec.message()));
    }
#elif defined(_WIN32)
    if (!schedule_xp_update(plan.target, exe_hash, ca_hash, restart, error)) return false;
#else
    fs::rename(plan.stage, plan.target, ec);
    if (ec) return fail(trf("Couldn't replace the AppImage: {0}", ec.message()));
#endif
    (void)restart;
    installed_ = true;
    return true;
}

void Updater::relaunch() {
#if defined(_WIN32)
    // The helper owns restart and must wait for this entire process to exit.
    return;
#endif
    if (!installed_) return;
    Plan plan;
    {
        std::lock_guard<std::mutex> lock(s_->mutex);
        plan = s_->plan;
    }
#if defined(__APPLE__)
    std::string target = plan.target.string();
    const char* args[] = {"/usr/bin/open", "-n", target.c_str(), nullptr};
#elif defined(_WIN32)
    std::string target = u8(plan.target);
    const char* args[] = {target.c_str(), nullptr};
#else
    std::string target = plan.target.string();
    const char* args[] = {target.c_str(), nullptr};
#endif
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)args);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    if (SDL_Process* p = SDL_CreateProcessWithProperties(props)) SDL_DestroyProcess(p);
    SDL_DestroyProperties(props);
}

void Updater::cleanup_leftovers() {
    std::error_code ec;
    fs::remove_all(work_dir(), ec);
#if defined(__APPLE__)
    fs::path exe = running_executable();
    fs::path bundle = exe.parent_path().parent_path().parent_path();
    if (bundle.extension() == ".app") {
        fs::remove_all(bundle.parent_path() / ".MetroZero-old.app", ec);
        fs::remove_all(bundle.parent_path() / ".MetroZero-update.app", ec);
    }
#elif defined(_WIN32)
    fs::path exe = running_executable();
    fs::path dir = exe.parent_path();
    if (dir.empty()) return;
    fs::remove_all(dir / ".metrozero-update", ec);  // older zip-based updates
    fs::path leftover = exe;
    leftover += ".new";
    fs::remove(leftover, ec);
    leftover = exe;
    leftover += ".old";
    fs::remove(leftover, ec);
    fs::remove(dir / "MetroZero.exe.new", ec);
    fs::remove(dir / ".metrozero-update-helper.exe", ec);
    fs::remove(dir / "cacert.pem.new", ec);
    fs::remove(dir / "cacert.pem.old", ec);
    fs::path manifest = dir / ".metrozero-update-old.txt";
    std::ifstream f(manifest);
    if (!f) return;
    std::string line;
    bool all = true;
    std::vector<std::string> keep;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        fs::path old = fs::path(std::u8string(line.begin(), line.end()));
        // Only ever delete "<something>.old" inside MetroZero's own folder.
        if (old.extension() != ".old" || old.parent_path().native().rfind(dir.native(), 0) != 0) continue;
        if (fs::exists(old, ec) && !fs::remove(old, ec)) { all = false; keep.push_back(line); }
    }
    f.close();
    if (all) fs::remove(manifest, ec);
    else {
        std::ofstream o(manifest, std::ios::trunc);
        for (const auto& k : keep) o << k << '\n';
    }
#else
    std::string appimage = env("APPIMAGE");
    if (!appimage.empty()) fs::remove(fs::path(appimage).parent_path() / ".MetroZero-update.AppImage", ec);
#endif
}

}  // namespace metrozero::update
