import hashlib
import importlib.util
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

src = Path(__file__).resolve().parents[1] / "src/payload"
spec = importlib.util.spec_from_file_location("labels",src / "unified.py")
u = importlib.util.module_from_spec(spec)
spec.loader.exec_module(u)


class OverlayEvidence(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.visible = self.root / u.LIB_RELATIVE
        self.backing = self.root / u.UPPER.relative_to("/") / u.LIB_RELATIVE
        self.visible.parent.mkdir(parents=True)
        self.backing.parent.mkdir(parents=True)
        self.visible.write_bytes((src / "libace-label-220.so").read_bytes())
        os.link(self.visible,self.backing)
        self.sha = u.SCREEN_PROFILES["219d268074105446f62aa57b52ecff5de31b784ac1f92514c002838ca921eff8"][1]
        self.mounts = "34 1 0:25 / / rw - overlay overlay rw,lowerdir=/overlay,upperdir=/oem/overlay/upper,workdir=/oem/overlay/work"
    def identity(self):
        return u.overlay_library_identity(self.mounts,self.visible.stat(),self.sha,self.root)

    def test_pinned_regular_upper(self):
        self.assertTrue(os.path.samestat(self.identity(),self.backing.stat()))
        self.sha="0"*64
        self.assertIsNone(self.identity())

    def test_reject_ambiguous_other_or_shadow_mounts(self):
        original=self.mounts
        for value in (original+"\n"+original,original.replace("upperdir=/oem", "upperdir=/tmp"),
                      original+"\n1 2 3:4 / /usr/local ro - ext4 /dev/root ro",
                      original+"\n1 2 3:4 / /oem/overlay ro - ext4 /dev/root ro"):
            self.mounts=value
            self.assertIsNone(self.identity())

    def test_reject_same_digest_other_inode_and_symlinks(self):
        self.backing.unlink()
        self.backing.write_bytes(self.visible.read_bytes())
        self.assertIsNone(self.identity())
        self.backing.unlink()
        self.backing.symlink_to(self.visible)
        self.assertIsNone(self.identity())
        self.backing.unlink()
        self.backing.parent.rmdir()
        self.backing.parent.symlink_to(self.visible.parent, target_is_directory=True)
        self.assertIsNone(self.identity())

    def test_deleted_map_does_not_activate(self):
        proc=self.root/"proc";pid=proc/"20";pid.mkdir(parents=True)
        gui=self.root/"gui";gui.touch();(pid/"exe").symlink_to(gui)
        st=self.visible.stat()
        digest="219d268074105446f62aa57b52ecff5de31b784ac1f92514c002838ca921eff8"
        from types import SimpleNamespace
        installer=u.Installer({},SimpleNamespace(GUI=gui,profile_version=str,digest=lambda b:hashlib.sha256(b).hexdigest()),SimpleNamespace())
        hook=src/"40-ace-label.sh"
        line=f"1-2 r-xp 00000000 {os.major(st.st_dev):x}:{os.minor(st.st_dev):x} {st.st_ino} {self.visible}"
        with patch.multiple(u,LIB=self.visible,HOOK=hook,PROC=proc):
            (pid/"maps").write_text(line+" (deleted)\n")
            self.assertEqual(installer.screen_state(digest)["State"],"pending-install")
            (pid/"maps").write_text(line+"\n")
            self.assertEqual(installer.screen_state(digest)["State"],"installed")
            for path in (pid/"ns",proc/"self/ns"):
                path.mkdir(parents=True)
                (path/"mnt").symlink_to("mnt:[421]")
            (proc/"self/mountinfo").write_text(self.mounts)
            backing=SimpleNamespace(st_dev=os.makedev(179,8),st_ino=st.st_ino)
            mapped=f"1-2 r-xp 00000000 b3:08 {st.st_ino} {self.visible}"
            with patch.object(u,"overlay_library_identity",return_value=backing):
                (pid/"maps").write_text(mapped+"\n")
                self.assertEqual(installer.screen_state(digest)["State"],"installed")
                (pid/"maps").write_text(mapped.replace("b3:08","b3:06")+"\n")
                self.assertEqual(installer.screen_state(digest)["State"],"pending-install")
                (pid/"maps").write_text(mapped+" (deleted)\n")
                self.assertEqual(installer.screen_state(digest)["State"],"pending-install")


if __name__=="__main__":
    unittest.main()
