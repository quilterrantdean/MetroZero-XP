"""Offline regression tests in disposable Git repositories (never the checkout)."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / "tools/sync_upstream.py"


class SyncUpstreamTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        # Ignore the machine's Git configuration, hooks and signing settings.
        self.env = dict(os.environ, GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
        self.git("init", "-b", "main")
        self.git("config", "user.name", "Sync Test")
        self.git("config", "user.email", "sync-test@example.invalid")
        self.git("config", "commit.gpgsign", "false")
        self.git("config", "core.autocrlf", "false")

    def git(self, *args):
        return subprocess.check_output(["git", *args], cwd=self.root, env=self.env, stderr=subprocess.PIPE)

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "-m", message)
        return self.git("rev-parse", "HEAD").decode().strip()

    def at(self, commit):
        # Only the isolated test repository's scratch branch is reset.
        self.git("reset", "--hard", commit)

    def sync(self, upstream, expected=0):
        run = subprocess.run([sys.executable, str(SCRIPT), upstream, "--message", "Test upstream merge"],
                             cwd=self.root, env=self.env, text=True, capture_output=True)
        self.assertEqual(run.returncode, expected, run.stdout + run.stderr)
        return run

    def assert_clean(self):
        self.assertEqual(self.git("status", "--porcelain"), b"")

    def test_workflow_modification_addition_deletion_and_conflict(self):
        self.write(".github/workflows/build.yml", "base workflow\n")
        self.write(".github/workflows/keep.yml", "keep fork version\n")
        self.write("code.cpp", "old code\n")
        base = self.commit("base")
        self.write(".github/workflows/build.yml", "XP fork workflow\n")
        self.write(".github/workflows/xp-release.yml", "fork release\n")
        fork = self.commit("fork XP")
        self.at(base)
        self.write(".github/workflows/build.yml", "upstream workflow\n")
        (self.root / ".github/workflows/keep.yml").unlink()
        self.write(".github/workflows/new.yml", "new upstream workflow\n")
        self.write("code.cpp", "new upstream code\n")
        upstream = self.commit("upstream release")
        self.at(fork)
        self.sync(upstream)
        self.assertEqual(self.git("diff", fork, "HEAD", "--", ".github/workflows"), b"")
        self.assertEqual((self.root / "code.cpp").read_text(), "new upstream code\n")
        parents = self.git("show", "-s", "--format=%P", "HEAD").decode().split()
        self.assertEqual(parents, [fork, upstream])
        self.assert_clean()
        after = self.git("rev-parse", "HEAD")
        self.sync(upstream)  # idempotent even though its workflows were excluded
        self.assertEqual(self.git("rev-parse", "HEAD"), after)

    def test_fast_forward_is_stopped_before_changing_workflows(self):
        self.write(".github/workflows/build.yml", "fork workflow\n")
        self.write("code.cpp", "old code\n")
        fork = self.commit("base")
        self.write(".github/workflows/build.yml", "upstream changed workflow\n")
        self.write("code.cpp", "new code\n")
        upstream = self.commit("release")
        self.at(fork)
        self.sync(upstream)
        self.assertEqual(self.git("diff", fork, "HEAD", "--", ".github/workflows"), b"")
        self.assertEqual(len(self.git("show", "-s", "--format=%P", "HEAD").split()), 2)
        self.assertEqual((self.root / "code.cpp").read_text(), "new code\n")
        self.assert_clean()

    def test_missing_fork_workflow_directory_stays_absent(self):
        self.write("code.cpp", "old code\n")
        fork = self.commit("base without workflows")
        self.write(".github/workflows/new.yml", "upstream workflow\n")
        self.write("code.cpp", "new code\n")
        upstream = self.commit("release")
        self.at(fork)
        self.sync(upstream)
        self.assertEqual(self.git("ls-tree", "HEAD", "--", ".github/workflows"), b"")
        self.assert_clean()

    def test_code_conflict_aborts_all_changes(self):
        self.write(".github/workflows/build.yml", "base\n")
        self.write("code.cpp", "base code\n")
        base = self.commit("base")
        self.write("code.cpp", "XP code\n")
        fork = self.commit("fork")
        self.at(base)
        self.write("code.cpp", "upstream code\n")
        self.write(".github/workflows/build.yml", "upstream workflow\n")
        upstream = self.commit("upstream")
        self.at(fork)
        result = self.sync(upstream, expected=1)
        self.assertIn("code.cpp", result.stderr)
        self.assertEqual(self.git("rev-parse", "HEAD").decode().strip(), fork)
        self.assertEqual((self.root / "code.cpp").read_text(), "XP code\n")
        self.assert_clean()

    def test_dirty_worktree_is_not_touched(self):
        self.write("code.cpp", "base\n")
        base = self.commit("base")
        self.write("code.cpp", "release\n")
        upstream = self.commit("release")
        self.at(base)
        self.write("code.cpp", "uncommitted local work\n")
        self.sync(upstream, expected=1)
        self.assertEqual((self.root / "code.cpp").read_text(), "uncommitted local work\n")
        self.assertEqual(self.git("rev-parse", "HEAD").decode().strip(), base)


if __name__ == "__main__":
    unittest.main()
