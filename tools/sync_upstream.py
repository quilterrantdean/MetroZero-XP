#!/usr/bin/env python3
"""Merge an upstream commit while keeping the fork's workflow tree unchanged.

Run from the repository root. Does not fetch or push; the release workflow owns
network/authentication. Code conflicts are aborted, never automatically resolved.
"""
from __future__ import annotations

import argparse
import subprocess
import sys

WORKFLOWS = ".github/workflows"


def git(*args: str, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], check=check, stdout=subprocess.PIPE)


def abort_merge() -> None:
    if git("rev-parse", "--quiet", "--verify", "MERGE_HEAD", check=False).returncode == 0:
        git("merge", "--abort")


def merge(upstream: str, message: str) -> int:
    # An abort must not erase any pre-existing user or runner changes.
    if git("status", "--porcelain", "--untracked-files=all").stdout:
        print("::error::Upstream sync requires a clean working tree.", file=sys.stderr)
        return 1
    before = git("rev-parse", "HEAD").stdout.decode().strip()
    upstream = git("rev-parse", "--verify", f"{upstream}^{{commit}}").stdout.decode().strip()
    ancestor = git("merge-base", "--is-ancestor", upstream, before, check=False).returncode
    if ancestor == 0:
        print("Fork already contains the upstream commit; no sync needed.")
        return 0
    if ancestor != 1:
        print("::error::Could not determine upstream ancestry.", file=sys.stderr)
        return 1

    # --no-ff is essential: --no-commit alone cannot stop a fast-forward from
    # updating HEAD (and its workflows) before we restore the fork's snapshot.
    result = git("merge", "--no-ff", "--no-commit", upstream, check=False)
    print(result.stdout.decode(errors="replace"), end="", flush=True)
    in_merge = git("rev-parse", "--quiet", "--verify", "MERGE_HEAD", check=False).returncode == 0
    if not in_merge or result.returncode not in (0, 1):
        abort_merge()
        print("::error::Could not prepare upstream merge.", file=sys.stderr)
        return 1

    try:
        # Remove all merged workflow entries, including additions and unmerged
        # stages. Then restore exactly the pre-merge fork snapshot. This also
        # handles an absent or empty workflows directory in the fork.
        git("rm", "-r", "-f", "--ignore-unmatch", "--", WORKFLOWS)
        if git("ls-tree", before, "--", WORKFLOWS).stdout:
            git("restore", f"--source={before}", "--staged", "--worktree", "--", WORKFLOWS)

        conflicts = git("diff", "--name-only", "--diff-filter=U", "-z").stdout
        if conflicts:
            names = ", ".join(name.decode(errors="replace") for name in conflicts.split(b"\0") if name)
            abort_merge()
            print(f"::error::Merge conflicts outside fork-owned workflows: {names}. "
                  "Resolve upstream integration manually, then retry.", file=sys.stderr)
            return 1
        git("diff", "--cached", "--exit-code", before, "--", WORKFLOWS)
        git("commit", "-m", message)
        print("Merged upstream; fork workflows preserved unchanged.")
        return 0
    except subprocess.CalledProcessError:
        abort_merge()
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("upstream", help="Fetched upstream commit")
    parser.add_argument("--message", required=True)
    args = parser.parse_args()
    return merge(args.upstream, args.message)


if __name__ == "__main__":
    sys.exit(main())
