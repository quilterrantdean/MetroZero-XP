# Upstream and releases

Last verified: 2026-11-26.

## Repository roles

- `sweatyeggs69/MetroZero` supplies upstream application releases.
- `quilterrantdean/MetroZero-XP` publishes the XP-specific builds. `main` is the release branch; `windows-xp-pentium4` is the older line.
- `.github/workflows/release-windows-xp.yml` polls upstream and supports manual dispatch. It syncs the selected upstream release, builds and verifies the XP executable, then publishes a fork release tagged `<upstream-tag>-xp`. `force` replaces an existing release; it does not clear dependency caches.

## Application update policy (owner-approved 2026-11-26)

The application checks **the fork**, not upstream. `src/update/fork_policy.h` owns the repository, default API feed, release-page URL, version normalization and package selection. `Updater::feed_url()` defaults to:

`https://api.github.com/repos/quilterrantdean/MetroZero-XP/releases/latest`

The existing `METROZERO_UPDATE_URL` environment override remains available for diagnostics. The GUI download-page action always opens the fork's latest release page, even with an overridden feed.

- `v1.6.1-xp` compares equal to executable version `1.6.1`: `-xp` identifies the distribution, not a prerelease. Real prerelease labels are retained, and GitHub draft/prerelease filtering is unchanged.
- Windows package selection requires `MetroZero-<version>-Windows-XP-x86-Prescott.zip`. It never falls back to an upstream x64 executable.
- **Manual installation only.** The installation plan remains disabled, so the GUI offers the download page rather than Download and install. The ZIP contains the executable, `cacert.pem` and `SHA256SUMS.txt`; extract the package and keep its executable and CA bundle together. The release does not expose a standalone checksum file for automatic installation.
- `--check-update` uses the same fork check. `--update install` cannot install a bundle automatically.
- Republishing the same numeric version does not create a new update notification. A newer numeric version is required.

Only newly compiled binaries include this policy. Existing installed binaries continue using their previous feed and must be replaced manually once.

## Validation

`tests/update_test.cpp` covers fork URLs, equal/newer/older XP tags, prerelease preservation, invalid tags and XP ZIP selection with x64 rejection. Native updater-core tests pass without zlib (the deflated ZIP test is skipped); this is not a full XP binary or hardware validation. GitHub Actions and owner hardware testing remain required.
