# Upstream and releases

Last verified: 2026-11-26.

## Repository roles

- `sweatyeggs69/MetroZero` supplies upstream application releases.
- `quilterrantdean/MetroZero-XP` publishes XP builds. `main` is the release branch; `windows-xp-pentium4` is the older line.
- `release-windows-xp.yml` polls upstream and supports manual dispatch. It syncs the selected upstream release, builds/verifies XP binaries, then publishes a fork release tagged `<upstream-tag>-xp`. `force` replaces an existing release; it does not clear dependency caches.

## In-application updates (owner-approved 2026-11-26)

**Keep Download and install functional, using this fork's XP binaries, never upstream x64.** The previous manual-download-only implementation misunderstood the request and is superseded.

`src/update/fork_policy.h` owns the repository, default API feed, release-page URL, version normalization and asset selection:

`https://api.github.com/repos/quilterrantdean/MetroZero-XP/releases/latest`

- The GUI release-page action opens this fork. Feed overrides are restricted to the fork feed or local diagnostic servers; arbitrary HTTPS upstream overrides cannot redirect normal update checks.
- `v1.6.1-xp` equals executable version `1.6.1`: `-xp` identifies the distribution, not a prerelease. Real prerelease labels and GitHub draft/prerelease filtering remain intact.
- Select only `MetroZero-<version>-Windows-XP-x86-Prescott.exe`, never a fallback x64 binary. Checksums and `cacert.pem` are mandatory; normal asset URLs must belong to this fork's release downloads.
- Download exe and CA bundle to adjacent `.new` files, verify SHA-256 against the release's `SHA256SUMS.txt`, and verify the executable's i386/PE32/GUI/subsystem 5.1 headers. The running binary's current CA bundle remains in use for TLS during both downloads.
- `src/update/fork_install.cpp` installs exe and CA together using backups/rollback on reported filesystem errors; the application then relaunches through the existing flow. Old files are removed on the next launch. This is not power-loss-atomic. No ROM, BIOS, portable userdata, saves or settings are replaced.
- Read-only locations and non-Windows builds cannot self-install. Older ZIP-only releases are not auto-installable; the UI must not fall back to upstream.
- The release workflow now publishes the standalone XP exe, `cacert.pem`, and `SHA256SUMS.txt` as well as the existing ZIP. The ZIP contents and checksum format stay unchanged.
- `--check-update` and the existing install CLI use the same updater path.

Installed older binaries retain their compiled-in behaviour and need replacing manually once. Republishing the same numeric version does not trigger a newer-version notification. To test a real update, use an older version of the new updater and a newer fork release with the required assets.

## Release notes and update test

Release titles and bodies mirror the **matching upstream tag**, not a generic XP description and not necessarily upstream latest. The workflow writes `.body` directly with `jq -j`, preserving Markdown and trailing newlines. The updater already displays that fork release body, so no separate upstream request or binary-side text is needed. Existing v1.5.0-xp, v1.6.1-xp, v1.7.0-xp and v1.7.1-xp release titles/bodies were synchronized and checked against upstream; their ZIP assets and tags were not replaced.

For the owner-requested end-to-end test, compile the current session branch (project version 1.6.1, with the corrected updater). This is a normal build-only run, not a release, and does not overwrite a published version. After merging PR #25, start a **new** release-workflow dispatch on `main`, tag `v1.7.1`, `force=true`, to publish the required standalone exe/CA/checksums as well as the ZIP. If a newer upstream version exists by then, use that matching tag instead.

Extract the 1.6.1 test artifact (exe plus its CA bundle) to a separate writable folder. Run it and check for updates: it should show the real upstream notes and offer Download and install for the newer fork version. Then Restart and update; confirm the new version launches and reports up to date. Before the release is republished with standalone assets, a no-download warning is still expected. Saves/settings may live in a shared user-data folder, so back them up before testing; do not assume that merely using a separate executable folder isolates user data.

## Validation

`tests/update_test.cpp` covers fork URLs, equal/newer/older XP tags, real prereleases, exact XP executable selection and x64 rejection, PE header rejection, paired exe/CA installation, and missing-stage/non-removable-backup failures without changing installed files. Both XP workflows run these native tests. They pass locally without optional zlib (deflated ZIP test skipped). Updater syntax also passes with SDL 3.2.26 headers on Linux. Address/undefined-behaviour sanitizer tests passed. Linux rename fault injection confirmed rollback after a denied final exe rename, both with and without an existing CA bundle.

Full Windows compilation, HTTPS download, renaming the running executable, relaunch and rollback under real Windows locks still need GitHub Actions/XP hardware validation. Do not describe local filesystem tests as XP end-to-end validation.
