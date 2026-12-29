"""Run the touchscreen-only transaction in a disposable root filesystem fixture."""
import base64
from contextlib import nullcontext
from hashlib import sha256
import json
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

SOURCE = Path(__file__).resolve().parents[1] / "src" / "payload"
spec = importlib.util.spec_from_file_location("unified", SOURCE / "unified.py")
u = importlib.util.module_from_spec(spec)
spec.loader.exec_module(u)
GUI = "219d268074105446f62aa57b52ecff5de31b784ac1f92514c002838ca921eff8"


class ScreenOnlyTests(unittest.TestCase):
    def setUp(self):
        d = TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.root = Path(d.name)
        mapping = {k: self.root / k for k in ("LIB", "HOOK", "PROC", "BACKUP", "BUILD_PROFILE", "BUILD_VERSION","FIRMWARE_LOCK","STOCK_LOCK")}
        patches = patch.multiple(u, **mapping)
        patches.start()
        self.addCleanup(patches.stop)
        u.BUILD_PROFILE.write_text("extended-decay71")
        u.BUILD_VERSION.write_text("rolling-1721d0f")
        u.PROC.mkdir()
        gui = self.root / "gui"
        gui.write_bytes(b"gui fixture")
        pa = SimpleNamespace(profile_version=str, GUI=gui, check_idle=Mock(), firmware_lock=nullcontext,
                             digest=lambda b: GUI if b == b"gui fixture" else sha256(b).hexdigest())
        self.req = {key:base64.b64encode((SOURCE / name).read_bytes()).decode() for key, name in
                    (("ScreenLib220", "libace-label-220.so"), ("ScreenHook", "40-ace-label.sh"))}
        self.machine = 0
        self.queue = []
        def request(_, endpoint):
            if endpoint == "server/job_queue/status":
                return {"result":{"queued_jobs":self.queue, "queue_state":"ready"}}
            return {"result":{"status":{"machine_state_manager":{"main_state":self.machine, "action_code":0},
                          "print_stats":{"state":"standby"}, "virtual_sdcard":{"is_active":False}, "idle_timeout":{"state":"Idle"}}}}
        pa.request = request
        self.i = u.Installer(self.req, pa, SimpleNamespace())
        self.i.verify_target = Mock()
        self.web = "2.01+6f11b089"
        self.pending = False
        self.persistent = True
        self.idle = True
        self.i.report = self.report

    def report(self):
        return dict(ScreenOnlyTarget=self.i.screen_only_target(self.web, GUI),
                    Persistent=self.persistent, Idle=self.idle,
                    Features={**{k:u.feature("available") for k in u.FEATURES},
                              "speed":u.feature("pending-install" if self.pending else "available"),
                              "screen":self.i.screen_state()})

    def run_action(self, keys=()):
        with patch.object(u.os, "geteuid", return_value=0):
            return self.i.apply("screen-only", keys)

    def test_exact_inactive_native_encodings(self):
        for mode in (False,0):
            self.assertTrue(u.maintenance_inactive({'maintenance_mode':mode}))
        for mode in (True,1,2,'0','',0.0,None,[]):
            self.assertFalse(u.maintenance_inactive({'maintenance_mode':mode}))

    def test_firmware_lock_stock_update_and_state_block_label_writes(self):
        with u.screen_firmware_lock(), self.assertRaises(BlockingIOError):
            self.run_action()
        u.STOCK_LOCK.touch()
        with self.assertRaisesRegex(ValueError,"stock firmware"):
            self.run_action()
        u.STOCK_LOCK.unlink()
        self.machine = 6
        with self.assertRaisesRegex(ValueError,"maintenance"):
            self.run_action()
        self.machine = 0
        self.queue = [{"job_id":"queued"}]
        with self.assertRaisesRegex(ValueError,"queue"):
            self.run_action()
        self.queue = []
        pid = u.PROC / "4321"
        pid.mkdir()
        (pid / "cmdline").write_bytes(b"/usr/bin/updateEngine\x00")
        with self.assertRaisesRegex(ValueError,"updater"):
            self.run_action()
        self.assertFalse(u.HOOK.exists())
        self.assertFalse(u.LIB.exists())

    def test_only_stages_verified_screen_pair_and_idempotent(self):
        report = self.run_action()
        self.assertEqual(report["Features"]["screen"]["State"], "pending-install")
        self.assertEqual(u.HOOK.read_bytes(), (SOURCE / "40-ace-label.sh").read_bytes())
        self.assertEqual(u.LIB.read_bytes(), (SOURCE / "libace-label-220.so").read_bytes())
        inode = u.LIB.stat().st_ino
        self.run_action()
        self.assertEqual(u.LIB.stat().st_ino, inode)
        self.assertFalse(u.BACKUP.exists())

    def test_second_write_failure_removes_only_owned_new_library(self):
        original_link = u.os.link
        def fail_hook(source, path):
            if path == u.HOOK:
                raise OSError("fixture hook write failed")
            original_link(source, path)
        with patch.object(u.os, "link", side_effect=fail_hook), self.assertRaisesRegex(OSError, "fixture"):
            self.run_action()
        self.assertFalse(u.LIB.exists())
        self.assertFalse(u.HOOK.exists())

    def test_verification_failure_preserves_replacement_and_reports_recovery(self):
        original = self.i.report
        def fail_after_writes():
            if u.HOOK.exists():
                u.HOOK.unlink()
                u.HOOK.write_bytes(b"subsequent foreign edit")
                raise RuntimeError("fixture final read failed")
            return original()
        self.i.report = fail_after_writes
        with self.assertRaisesRegex(RuntimeError, "recovery stopped"):
            self.run_action()
        self.assertEqual(u.HOOK.read_bytes(), b"subsequent foreign edit")
        receipt, = u.BACKUP.glob("screen-recovery-*.json")
        self.assertEqual(len(json.loads(receipt.read_text())["components"]), 2)

    def test_old_owned_library_restored_after_hook_failure(self):
        old = (SOURCE / "libace-label-212.so").read_bytes()
        u.LIB.write_bytes(old)
        u.LIB.chmod(0o640)
        original_link = u.os.link
        def fail_hook(source, path):
            if path == u.HOOK:
                raise OSError("fixture hook write failed")
            original_link(source, path)
        with patch.object(u.os, "link", side_effect=fail_hook), self.assertRaisesRegex(OSError, "fixture"):
            self.run_action()
        self.assertEqual(u.LIB.read_bytes(), old)
        self.assertEqual(u.LIB.stat().st_mode & 0o777, 0o640)
        self.assertEqual([p.read_bytes() for p in u.BACKUP.iterdir()], [old])

    def test_refuses_extra_selection_wrong_build_provider_or_pending_changes(self):
        with self.assertRaisesRegex(ValueError, "additional"):
            self.run_action(["compat"])
        for key, wrong in (("pending",True),("web","2.01+unknown"),("idle",False),("persistent",False)):
            with self.subTest(key=key):
                old = getattr(self,key)
                setattr(self,key,wrong)
                with self.assertRaises(ValueError):
                    self.run_action()
                setattr(self,key,old)
        u.BUILD_VERSION.write_text("other")
        with self.assertRaisesRegex(ValueError, "1721d0f"):
            self.run_action()
        self.assertFalse(u.LIB.exists())
        self.assertFalse(u.HOOK.exists())


if __name__ == "__main__":
    unittest.main()
