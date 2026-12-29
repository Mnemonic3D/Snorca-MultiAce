import importlib.util
from pathlib import Path
import unittest

source = Path(__file__).resolve().parents[1] / 'src/payload/firmware-slot.py'
spec = importlib.util.spec_from_file_location('slot_evidence',source)
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


class EvidenceTests(unittest.TestCase):
    def test_reads_independent_slot_fields(self):
        mounts = ('4 1 0:22 / / rw - overlay overlay rw,lowerdir=/rom,upperdir=/overlay\n'
                  '5 4 179:6 / /rom ro - ext4 /dev/root ro')
        self.assertEqual(m.running_slot('androidboot.slot_suffix=_b quiet',mounts,
                                        lambda dev:'PARTNAME=rootfs_b' if dev=='179:6' else ''), ('B','B'))
        self.assertEqual(m.running_slot('androidboot.slot_suffix=_b quiet',mounts,
                                        lambda _:'PARTNAME=rootfs_a'), ('B','A'))
        self.assertEqual(m.running_slot('android_slotsufix=_a androidboot.slot_suffix=_b',mounts,lambda _:''),('',''))
        self.assertEqual(m.running_slot('androidboot.slot_suffix=_a',mounts.replace('/rom,','/another,'),lambda _:''),('A',''))

    def test_exact_physical_overlay_joins_partuuid_and_partition_label(self):
        mounts = ('16 34 179:6 / /overlay rw,relatime - squashfs /dev/root ro,errors=continue\n'
                  '31 16 179:6 / /overlay/overlay rw,relatime - squashfs /dev/root ro,errors=continue\n'
                  '34 1 0:25 / / rw,noatime - overlay overlay rw,lowerdir=/overlay,upperdir=/oem/overlay/upper,workdir=/oem/overlay/work')
        cmd = 'android_slotsufix=_a root=PARTUUID=12345678-1234-1234-1234-123456789abc'
        uevent = lambda dev:'PARTNAME=system_a' if dev == '179:6' else ''
        self.assertEqual(m.running_slot(cmd,mounts,uevent,lambda _:'179:6'),('A','A'))
        for wrong in ('179:7','0:25',''):
            self.assertEqual(m.running_slot(cmd,mounts,uevent,lambda _:wrong),('A',''))
        self.assertEqual(m.running_slot(cmd+' root=/dev/root',mounts,uevent,lambda _:'179:6'),('A',''))

    def test_optional_vendor_display(self):
        probe=source.with_name("firmware-probe.py")
        env={"__name__":"slot_test"}
        exec(probe.read_text(),env)
        for fields,expected in (({},""),({"Active Firmware":"B"},"B"),({"Active Firmware":"unknown"},"")):
            self.assertEqual(env["displayed_slot"](fields),expected)

    def test_requires_agreement_in_both_directions(self):
        from unittest.mock import patch
        for expected in ("A","B"):
            with patch.object(m,"slot_text",return_value=""), patch.object(m,"running_slot",return_value=(expected,expected)):
                self.assertEqual(m.proven_running_slot(),expected)
        for bad in (("A","B"),("B",""),("","")):
            with patch.object(m,"slot_text",return_value=""), patch.object(m,"running_slot",return_value=bad),self.assertRaises(ValueError):
                m.proven_running_slot()


if __name__=="__main__":
    unittest.main()
