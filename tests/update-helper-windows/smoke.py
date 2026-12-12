"""Exercise the production post-exit helper against real Windows image/file locks.

The staged program is this test runner, not MetroZero or game content. It only
writes a restart marker. Its PE subsystem fields are patched to match the XP
header policy; this does not claim that MSVC's runtime works on XP.
"""
import ctypes
from ctypes import wintypes
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

RUNNER = Path(sys.argv[1]).resolve()
# Do not pass the runner path to unittest's command-line parser.
sys.argv = sys.argv[:1]


class WindowsHelperSmoke(unittest.TestCase):
    def run_update(self, *, restart, temporary_ca_lock, legacy_name):
        root = Path(tempfile.mkdtemp(prefix="MetroZero versão & % test "))
        self.addCleanup(self.cleanup_folder, root)
        old = root / ("MetroZero-1.6.1-Windows-XP-x86-Prescott.exe" if legacy_name else "MetroZero.exe")
        shutil.copy2(RUNNER, old)
        current_bytes = old.read_bytes()
        new_bytes = bytearray(current_bytes)
        pe_offset = struct.unpack_from("<I", new_bytes, 60)[0]
        self.assertEqual(struct.unpack_from("<H", new_bytes, pe_offset + 4)[0], 0x14C, "Configure CMake with -A Win32")
        self.assertEqual(struct.unpack_from("<H", new_bytes, pe_offset + 24)[0], 0x10B)
        struct.pack_into("<HH", new_bytes, pe_offset + 24 + 48, 5, 1)
        struct.pack_into("<H", new_bytes, pe_offset + 24 + 68, 2)
        staged = root / "MetroZero.exe.new"
        staged.write_bytes(new_bytes)
        ca = root / "cacert.pem"
        ca.write_bytes(b"old test CA\n")
        ca_new = root / "cacert.pem.new"
        ca_new.write_bytes(b"new test CA\n")
        exe_hash = hashlib.sha256(new_bytes).hexdigest()
        ca_hash = hashlib.sha256(ca_new.read_bytes()).hexdigest()
        locked = None
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p,
                                      wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
        kernel.CreateFileW.restype = wintypes.HANDLE
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        try:
            if temporary_ca_lock:
                # Deny rename/delete on the installed CA to exercise retries/rollback.
                locked = kernel.CreateFileW(str(ca), 0x80000000, 0, None, 3, 0, None)
                self.assertNotEqual(locked, ctypes.c_void_p(-1).value)
            parent = subprocess.Popen([str(old), "--parent", exe_hash, ca_hash, "1" if restart else "0"], cwd=root)
            self.addCleanup(self.stop_process, parent)
            time.sleep(0.4)
            self.assertIsNone(parent.poll(), "Parent must remain alive during the shutdown delay")
            self.assertEqual(old.read_bytes(), current_bytes)
            if not temporary_ca_lock:
                self.assertEqual(ca.read_bytes(), b"old test CA\n")
            self.assertTrue(staged.exists())
            self.assertFalse((root / "restarted.txt").exists())
            self.assertEqual(parent.wait(timeout=15), 0,
                             (root / "schedule-error.txt").read_text() if (root / "schedule-error.txt").exists() else "Parent failed")
            if locked is not None:
                # The parent is gone but the CA is still locked. The helper must not
                # install only the exe; it must retry the paired installation.
                time.sleep(1)
                self.assertTrue(staged.exists())
                kernel.CloseHandle(locked)
                locked = None
            deadline = time.monotonic() + 20
            while time.monotonic() < deadline:
                if (root / "MetroZero-update-error.txt").exists():
                    self.fail((root / "MetroZero-update-error.txt").read_text())
                if not staged.exists() and (not restart or (root / "restarted.txt").exists()):
                    break
                time.sleep(0.1)
            self.assertFalse(staged.exists(), "Helper did not finish the update")
            self.assertEqual((root / "MetroZero.exe").read_bytes(), new_bytes)
            self.assertEqual(ca.read_bytes(), b"new test CA\n")
            self.assertEqual(Path(str(old) + ".old").read_bytes(), current_bytes)
            self.assertEqual((root / "cacert.pem.old").read_bytes(), b"old test CA\n")
            self.assertFalse(ca_new.exists())
            if restart:
                self.assertEqual((root / "restarted.txt").read_text(), "MetroZero.exe")
            else:
                time.sleep(0.3)
                self.assertFalse((root / "restarted.txt").exists())
        finally:
            if locked is not None:
                kernel.CloseHandle(locked)

    @staticmethod
    def stop_process(process):
        if process.poll() is None:
            process.kill()
            process.wait(timeout=10)

    @staticmethod
    def cleanup_folder(root):
        # The detached helper/restarted runner may need a moment to release its image.
        for attempt in range(50):
            try:
                shutil.rmtree(root)
                return
            except PermissionError:
                if attempt == 49:
                    raise
                time.sleep(0.1)

    def test_legacy_filename_updates_after_exit_and_restarts(self):
        self.run_update(restart=True, temporary_ca_lock=False, legacy_name=True)

    def test_canonical_filename_retries_locked_ca_without_restarting(self):
        self.run_update(restart=False, temporary_ca_lock=True, legacy_name=False)


if __name__ == "__main__":
    unittest.main(verbosity=2)
