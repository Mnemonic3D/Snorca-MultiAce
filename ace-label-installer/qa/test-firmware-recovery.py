import hashlib, io, os, tarfile, tempfile, unittest
from pathlib import Path
from importlib.util import spec_from_file_location, module_from_spec
from unittest.mock import patch
src=Path(__file__).resolve().parents[1]/"src/recovery/files.py"
spec=spec_from_file_location("printer_recovery",src)
helper=module_from_spec(spec)
spec.loader.exec_module(helper)
class Transaction(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.base=Path(self.tmp.name)
        for key,path in (("CONFIG","oem/printer_data/config"),("PROVIDER","oem/apps/multiace"),("JOURNAL","oem/.snorca-patch-backups"),("STAGE","userdata/web_upgrade.bin"),("LOCK","lock")):
            val=self.base/path
            setattr(self,key,val)
            scope=patch.object(helper,key,str(val));scope.start();self.addCleanup(scope.stop)
        (self.CONFIG/"extended").mkdir(parents=True)
        (self.CONFIG/"extended/extended2.cfg").write_bytes(b"settings")
        (self.CONFIG/"extended/ace.cfg").write_bytes(b"user settings")
        (self.PROVIDER/"multiace-2.00").mkdir(parents=True)
        (self.PROVIDER/"multiace-2.00/ace.py").write_bytes(b"provider")
        (self.PROVIDER/"latest").symlink_to("multiace-2.00")
        (self.JOURNAL/"19-rc1-managed").mkdir(parents=True)
        (self.JOURNAL/"19-rc1-managed/original").write_bytes(b"original")
        self.STAGE.parent.mkdir(mode=0o700)
    def test_capture_and_preserve_links(self):
        buf=io.BytesIO();helper.archive(buf,True);buf.seek(0)
        with tarfile.open(fileobj=buf) as tf:
            entries={Path(i.name).name:i for i in tf}
            self.assertTrue(entries["latest"].issym())
            self.assertEqual(tf.extractfile(entries["ace.cfg"]).read(),b"user settings")
            self.assertEqual(tf.extractfile(entries["original"]).read(),b"original")
            self.assertEqual(tf.extractfile(entries["ace.py"]).read(),b"provider")
    def test_capture_refuses_existing_upload(self):
        self.STAGE.write_bytes(b"other");self.assertRaises(ValueError,helper.archive,io.BytesIO(),True)
    def test_target_cleanup(self):
        self.STAGE.write_bytes(b"expected")
        self.STAGE.chmod(0o600)
        metadata={"/proc/sys/kernel/random/boot_id":"new","/etc/BUILD_PROFILE":"extended-decay71","/etc/BUILD_VERSION":"rolling-1721d0f"}
        digest=hashlib.sha256(b"expected").hexdigest()
        proof=hashlib.sha256(b"unique upload attempt").hexdigest()
        with patch.object(helper,"read_text",metadata.__getitem__):
            self.assertRaises(ValueError,helper.clean,"old",proof,lambda:None,digest)
            if os.geteuid()!=0:self.skipTest("requires isolated uid 0 for file ownership checks")
            marker=Path(helper.dispatch_mark())
            self.assertIn("marker missing",helper.clean("new",proof,lambda:None,digest))
            marker.write_text(digest+"bad")
            marker.chmod(0o600)
            self.assertIn("contents differ",helper.clean("new",proof,lambda:None,digest))
            marker.write_text(proof+"\n")
            self.assertIn("contents differ",helper.clean("new","f"*64,lambda:None,digest,inspect_only=True))
            self.assertEqual(helper.clean("new",proof,lambda:None,digest,inspect_only=True),"Ready")
            self.assertTrue(marker.exists() and self.STAGE.exists())
            with marker.open("rb"):
                self.assertIn("in use",helper.clean("new",proof,lambda:None,digest))
            with self.STAGE.open("rb"):
                self.assertIn("in use",helper.clean("new",proof,lambda:None,digest))
            self.assertIn("differ",helper.clean("new",proof,lambda:None,"0"*64))
            self.assertIn("Removed",helper.clean("new",proof,lambda:None,digest))
            self.assertFalse(marker.exists())
            self.assertEqual(helper.clean("new",proof,lambda:None,digest),"Already clean")
            self.assertIn("marker missing",helper.clean("new",proof,lambda:None,digest,inspect_only=True))
            marker.write_text(proof+"\n");marker.chmod(0o600)
            self.assertTrue((self.JOURNAL/"19-rc1-managed/original").is_file())
            self.STAGE.symlink_to(self.CONFIG/"extended/ace.cfg")
            self.assertIn("Preserved",helper.clean("new",proof,lambda:None,digest))
            self.assertEqual((self.CONFIG/"extended/ace.cfg").read_bytes(),b"user settings")
if __name__=="__main__":unittest.main()
