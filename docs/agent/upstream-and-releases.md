# Upstream and releases

Last verified: 2026-11-26.

## Repository roles

- `sweatyeggs69/MetroZero` supplies upstream application releases.
- `quilterrantdean/MetroZero-XP` publishes XP builds. `main` is the release branch; `windows-xp-pentium4` is the older line.
- `release-windows-xp.yml` polls upstream and supports manual dispatch. It syncs the selected upstream release, builds/verifies XP binaries, then publishes a fork release tagged `<upstream-tag>-xp`. `force` replaces an existing release; it does not clear dependency caches.

## Fork-owned workflows during upstream sync

Owner-approved policy: preserve **all of `.github/workflows/` from the fork**, including existing upstream-origin workflows. Upstream additions, edits, deletions and conflicts in that directory are excluded from automated integration; this does not delete existing fork workflows. Code outside that directory follows normal Git merging and unresolved conflicts abort the entire merge.

Release run 50935520122 detected v1.8.1 and merged successfully, but GitHub refused the push because it modified upstream `.github/workflows/build.yml` without Workflows permission. `contents: write` does not grant that permission. The generic branch-protection diagnostic was misleading.

`tools/sync_upstream.py` performs a clean-tree check, then `git merge --no-ff --no-commit`, restores the complete pre-merge workflow tree, rejects remaining conflicts, verifies no staged workflow diff, and creates a two-parent merge commit. `--no-ff` prevents a fast-forward bypassing the restore. No temporary commit carrying changed workflow content is created. The upstream commit remains an ancestor, so subsequent syncs do not repeatedly merge the same release. Fetch, push, permissions and publication stay in the workflow; no new credentials are needed by this design. The push error now points to Git's actual rejection instead of assuming branch protection.

Validation: five offline Git regression tests (workflow modify/add/delete/conflict, fast-forward, missing directory, code-conflict abort, dirty-tree protection) pass. Also tested actual fork base `fce580f` + upstream v1.8.1 (`85a2069`) in an isolated local clone: successful merge, clean tree, upstream ancestry retained, and byte-identical workflow tree. This is a local merge validation, not proof of a successful GITHUB_TOKEN push or XP build; validate the next release run after owner merge. No v1.8.1 integration into the session branch, main push or publication was performed as part of that isolated test.

## In-application updates (owner-approved 2026-11-26)

**Keep Download and install functional, using this fork's XP binaries, never upstream x64.** The previous manual-download-only implementation misunderstood the request and is superseded.

`src/update/fork_policy.h` owns the repository, default API feed, release-page URL, version normalization and asset selection:

`https://api.github.com/repos/quilterrantdean/MetroZero-XP/releases/latest`

- The GUI release-page action opens this fork. Feed overrides are restricted to the fork feed or local diagnostic servers; arbitrary HTTPS upstream overrides cannot redirect normal update checks.
- `v1.6.1-xp` equals executable version `1.6.1`: `-xp` identifies the distribution, not a prerelease. Real prerelease labels and GitHub draft/prerelease filtering remain intact.
- Publish and install the executable as **`MetroZero.exe`**. The updater prefers that stable asset name; exact historical `MetroZero-<version>-Windows-XP-x86-Prescott.exe` assets remain readable for migration, never x64 assets. Checksums and `cacert.pem` are mandatory; normal asset URLs must belong to this fork's release downloads.
- Download exe and CA bundle to adjacent `.new` files, verify SHA-256 against the release's `SHA256SUMS.txt`, and verify the executable's i386/PE32/GUI/subsystem 5.1 headers. The running binary's current CA bundle remains in use for TLS during both downloads.
- **XP cannot rename the running image on the owner's machine** (owner-tested: download and verification succeeded; installation failed with permission denied). Never swap files from inside the running application.
- `install()` starts a temporary copy of the current binary (`.metrozero-update-helper.exe`) in a dedicated helper mode, then the UI exits normally to flush saves. The helper waits on an inherited SYNCHRONIZE handle to the exact parent process (120-second limit, no PID reuse race). Its mode is handled before console attachment, SDL/settings initialization or startup cleanup.
- After process exit the helper rechecks both staged SHA-256 values, validates PE32/XP headers, and calls `fork_install.cpp` to replace exe and CA together. Temporary locks get up to 60 attempts at 500 ms intervals; rollback failures stop retries. The helper restarts `MetroZero.exe` only after both files are installed. The update CLI schedules installation without restart.
- Legacy executable names migrate to `MetroZero.exe`; a different pre-existing `MetroZero.exe` blocks migration rather than being overwritten. Backups remain for recovery (canonical backups/helper are cleaned on subsequent startup; a migrated legacy-named backup may remain). Failures after the app closes show a dialog and write `MetroZero-update-error.txt`. This is not power-loss-atomic. No ROM, BIOS, portable userdata, saves or settings are replaced.
- Read-only locations and non-Windows builds cannot self-install. Older ZIP-only releases are not auto-installable; the UI must not fall back to upstream.
- The release workflow now publishes the standalone XP exe, `cacert.pem`, and `SHA256SUMS.txt` as well as the existing ZIP. The ZIP filename remains versioned; its executable is now `MetroZero.exe`. Both workflows use checksum entries relative to the package folder.
- `--check-update` and the existing install CLI use the same updater path.

Installed older binaries retain their compiled-in behaviour and need replacing manually once. Republishing the same numeric version does not trigger a newer-version notification. To test a real update, use an older version of the new updater and a newer fork release with the required assets.

## Follow-up test deployment

The earlier test artifact has the old running-image swap and cannot gain the helper fix through a PR merge alone. Use a newly built 1.6.1 artifact from the session branch, then republish a newer release from `main` after merging the helper/name changes. The target release must also contain the new helper-capable code; updating into the old 1.7.1 binary would reintroduce its old installer for subsequent updates. Historical named XP assets remain acceptable to the new downloader, but newly published releases must use `MetroZero.exe`.

## Release notes and update test

Release titles and bodies mirror the **matching upstream tag**, not a generic XP description and not necessarily upstream latest. The workflow writes `.body` directly with `jq -j`, preserving Markdown and trailing newlines. The updater already displays that fork release body, so no separate upstream request or binary-side text is needed. Existing v1.5.0-xp, v1.6.1-xp, v1.7.0-xp and v1.7.1-xp release titles/bodies were synchronized and checked against upstream; their ZIP assets and tags were not replaced.

For the owner-requested end-to-end test, compile the current session branch (project version 1.6.1, with the corrected updater). This is a normal build-only run, not a release, and does not overwrite a published version. After merging PR #26, start a **new** release-workflow dispatch on `main`, tag `v1.7.1`, `force=true`, to publish the required standalone exe/CA/checksums as well as the ZIP. If a newer upstream version exists by then, use that matching tag instead.

Extract the 1.6.1 test artifact (exe plus its CA bundle) to a separate writable folder. Run it and check for updates: it should show the real upstream notes and offer Download and install for the newer fork version. Then Restart and update; confirm the new version launches and reports up to date. Before the release is republished with standalone assets, a no-download warning is still expected. Saves/settings may live in a shared user-data folder, so back them up before testing; do not assume that merely using a separate executable folder isolates user data.

## Validation

`tests/update_test.cpp` covers fork URLs, equal/newer/older XP tags, real prereleases, exact XP executable selection and x64 rejection, PE header rejection, paired exe/CA installation, and missing-stage/non-removable-backup failures without changing installed files. Both XP workflows run these native tests. They pass locally without optional zlib (deflated ZIP test skipped). Updater syntax also passes with SDL 3.2.26 headers on Linux. Address/undefined-behaviour sanitizer tests passed. Linux rename fault injection confirmed rollback after a denied final exe rename, both with and without an existing CA bundle.

The post-exit implementation adds protocol, stable-name preference and legacy-migration tests. A dedicated Windows CI smoke test (`tests/update-helper-windows`) builds a 32-bit test parent and exercises the production helper against real Windows image locks, restart, Unicode/space/shell-character folder names, and temporary CA locks. It uses only synthetic/test binaries, never ROM-derived content. Run **48990294653** passed both jobs: full MinGW XP build/PE baseline/package checks (4m33s), and the 32-bit helper smoke tests on Windows (36s), on source commit `b6ef887`. Its build-only artifact is version **1.6.1**, named `MetroZero-Windows-XP-x86-Prescott`, containing `MetroZero.exe`, `cacert.pem` and checksums. Real XP end-to-end installation/restart remains owner validation; modern Windows CI is not XP hardware coverage.
