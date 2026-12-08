"""Offline tests against files from the two published multiACE tags.

Run with the fixture directory as argument; each version subdirectory contains
the original main.py (and, for 1.97, preflight_core.py).
"""
import importlib.util
import os
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch


FIXTURES = Path(sys.argv.pop(1))
PAYLOAD = Path(__file__).resolve().parents[1] / 'src' / 'payload'
spec = importlib.util.spec_from_file_location("addon_pressure", PAYLOAD / "pressure-advance.py")
pa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pa)
LIVE_MATCHES = pa.live_matches
IDLE = pa.check_idle
PATCHES = {v: (PAYLOAD / f'multiace-pressure-advance-{v}.patch').read_text() for v in (*pa.RELEASES, '1.97-ace', '1.97-rc1', '1.97-ace-rc1')}


class InstallerTest(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.target = Path(t.name)
        pa.GUI = self.target / 'gui'
        pa.GUI.touch()
        pa.PERSISTENCE = self.target / 'debug'
        pa.PERSISTENCE.touch()
        pa.EXTRUDER = self.target / "klipper" / "extruder.py"
        pa.EXTRUDER.parent.mkdir()
        pa.TASK_CONFIG = self.target / "print_task_config.py"
        pa.BACKEND = self.target / 'main.py'
        pa.SERVICE = str(self.target / 'S98multiace-web')
        service = Path(pa.SERVICE)
        service.touch(mode=0o755)
        self.live = False
        self.restarts = 0
        for ctx in (patch.object(os, 'geteuid', return_value=0),
                    patch.object(os, 'fchown'),
                    patch.object(pa, 'live_matches', side_effect=lambda version, state: self.live == state),
                    patch.object(pa, 'restart_and_verify', side_effect=self.restart),
                    patch.object(pa, 'check_idle')):
            ctx.start()
            self.addCleanup(ctx.stop)

    def restart(self, state):
        self.restarts += 1
        self.live = state

    def stock(self, v):
        if v == '1.97':
            shutil.copyfile(FIXTURES / v / 'print_task_config.py', pa.TASK_CONFIG)
        for name, hashes in pa.RELEASES[v].items():
            b = (FIXTURES / v / name).read_bytes()
            self.assertEqual(pa.digest(b), hashes[0])
            pa.target_path(name).write_bytes(b)

    def run_action(self, action):
        return pa.update(action, PATCHES)

    def roundtrip(self, v):
        self.stock(v)
        self.assertEqual(self.run_action('status'), f'available {v}')
        expected_install = 'pending-install 1.97' if v == '1.97' else 'installed'
        self.assertEqual(self.run_action('install'), expected_install)
        if v == '1.97':
            self.assertEqual(self.run_action('status'), expected_install)
            self.assertFalse(self.live)
            self.live = True  # Simulate a successful printer reboot.
        self.assertEqual(self.run_action('status'), f'installed {v}')
        self.assertEqual(self.run_action('install'), 'already installed')
        self.assertEqual(self.restarts, 0 if v == '1.97' else 1)
        for name, hashes in pa.RELEASES[v].items():
            self.assertEqual(pa.digest(pa.target_path(name).read_bytes()), hashes[1])
        expected_remove = 'pending-restore 1.97' if v == '1.97' else 'removed'
        self.assertEqual(self.run_action('remove'), expected_remove)
        if v == '1.97':
            self.assertEqual(self.run_action('status'), expected_remove)
            self.live = False
        self.assertEqual(self.run_action('remove'), 'already removed')
        self.assertEqual(self.restarts, 0 if v == "1.97" else 2)
        for name in pa.RELEASES[v]:
            self.assertEqual(pa.target_path(name).read_bytes(), (FIXTURES / v / name).read_bytes())

    def test_127_roundtrip(self):
        self.roundtrip('1.27b')

    def test_197_roundtrip(self):
        self.roundtrip('1.97')

    def ace_files(self):
        self.stock("1.97")
        stock = (FIXTURES / "paxx-live/extruder.py").read_bytes()
        template = pa.target_path("extruder_ace.py")
        pa.EXTRUDER.write_bytes(stock)
        template.write_bytes(stock)
        shutil.copyfile(FIXTURES / "1.97/extruder.py", pa.target_path("extruder_pre_multiace.py"))
        return stock, template

    def test_ace_template_switch_and_restore(self):
        stock, template = self.ace_files()
        normal = pa.EXTRUDER.with_name("extruder_pre_multiace.py")
        normal.write_bytes((FIXTURES / "1.97/extruder.py").read_bytes())
        self.assertEqual(self.run_action("status"), "available 1.97")
        self.assertEqual(self.run_action("install"), "pending-install 1.97")
        self.assertEqual(pa.digest(template.read_bytes()), pa.ACE_HASHES[1])
        self.assertEqual(template.read_bytes(), pa.EXTRUDER.read_bytes())
        self.live = True
        self.assertEqual(self.run_action("status"), "installed 1.97")
        # Upstream copies the normal and ACE templates verbatim on mode switch.
        shutil.copyfile(normal, pa.EXTRUDER)
        self.assertEqual(self.run_action("status"), "installed 1.97")
        self.assertEqual(pa.digest(pa.EXTRUDER.read_bytes()), pa.RELEASES["1.97"]["extruder.py"][1])
        shutil.copyfile(template, pa.EXTRUDER)
        self.assertEqual(self.run_action("status"), "installed 1.97")
        self.assertEqual(self.run_action("remove"), "pending-restore 1.97")
        self.assertEqual(pa.EXTRUDER.read_bytes(), stock)
        self.assertEqual(template.read_bytes(), stock)
        self.assertEqual(normal.read_bytes(), (FIXTURES / "1.97/extruder.py").read_bytes())

    def test_normal_mode_templates_install_and_restore(self):
        _, template = self.ace_files()
        normal = pa.target_path("extruder_pre_multiace.py")
        source = (FIXTURES / "1.97/extruder.py").read_bytes()
        normal.write_bytes(source)
        pa.EXTRUDER.write_bytes(source)
        self.assertEqual(self.run_action("install"), "pending-install 1.97")
        self.live = True
        self.assertEqual(normal.read_bytes(), pa.EXTRUDER.read_bytes())
        shutil.copyfile(template, pa.EXTRUDER)
        self.assertEqual(self.run_action("status"), "installed 1.97")
        self.assertEqual(self.run_action("remove"), "pending-restore 1.97")
        self.assertEqual(normal.read_bytes(), source)
        self.assertEqual(template.read_bytes(), (FIXTURES / "paxx-live/extruder.py").read_bytes())

    def test_rc1_upgrade_and_restore_without_backups(self):
        self.stock("1.97")
        old_parts = pa.split_patch(PATCHES["1.97-rc1"].encode(), pa.RELEASES["1.97"])
        for name, (stock, _) in pa.RELEASES["1.97"].items():
            path = pa.target_path(name)
            path.write_bytes(pa.apply_patch(path.read_bytes(), old_parts[name], pa.RC1_HASHES[stock]))
        self.assertEqual(self.run_action("status"), "upgrade 1.97")
        self.assertEqual(self.run_action("install"), "pending-install 1.97")
        self.live = True
        self.assertEqual(self.run_action("status"), "installed 1.97")
        self.assertEqual(self.run_action("remove"), "pending-restore 1.97")
        for name in pa.RELEASES["1.97"]:
            self.assertEqual(pa.target_path(name).read_bytes(), (FIXTURES / "1.97" / name).read_bytes())

    def rc1_ace_files(self):
        ace, template = self.ace_files()
        normal = pa.target_path("extruder_pre_multiace.py")
        normal.write_bytes((FIXTURES / "1.97/extruder.py").read_bytes())
        old_parts = pa.split_patch(PATCHES["1.97-rc1"].encode(), pa.RELEASES["1.97"])
        old_ace = pa.split_patch(PATCHES["1.97-ace-rc1"].encode(), {"extruder.py": pa.ACE_HASHES})["extruder.py"]
        for name, (stock, _) in pa.RELEASES["1.97"].items():
            path = pa.target_path(name)
            if name == "extruder.py":
                template.write_bytes(pa.apply_patch(ace, old_ace, pa.RC1_HASHES[pa.ACE_HASHES[0]]))
                shutil.copyfile(template, path)
            else:
                path.write_bytes(pa.apply_patch(path.read_bytes(), old_parts[name], pa.RC1_HASHES[stock]))
        return ace, template, normal

    def test_rc1_ace_upgrade_with_stock_normal_template(self):
        ace, template, normal = self.rc1_ace_files()
        self.assertEqual(self.run_action("status"), "upgrade 1.97")
        self.assertEqual(self.run_action("install"), "pending-install 1.97")
        self.live = True
        shutil.copyfile(normal, pa.EXTRUDER)
        self.assertEqual(self.run_action("status"), "installed 1.97")
        self.assertEqual(self.run_action("remove"), "pending-restore 1.97")
        self.assertEqual(normal.read_bytes(), pa.EXTRUDER.read_bytes())
        self.assertEqual(pa.digest(normal.read_bytes()), pa.RELEASES["1.97"]["extruder.py"][0])
        self.assertEqual(template.read_bytes(), ace)

    def test_failed_rc1_upgrade_preserves_normal_mode_and_old_ace_files(self):
        _, template, normal = self.rc1_ace_files()
        shutil.copyfile(normal, pa.EXTRUDER)  # RC1 left the normal template stock.
        self.assertEqual(self.run_action("status"), "upgrade 1.97")
        expected = pa.check_target()[2]
        write = pa.write_atomic
        def fail_on_template(path, data, metadata):
            if path == template:
                raise OSError("test write failure")
            write(path, data, metadata)
        with patch.object(pa, "write_atomic", side_effect=fail_on_template):
            with self.assertRaisesRegex(RuntimeError, "Restored"):
                self.run_action("install")
        self.assertEqual(pa.check_target()[2], expected)

    def test_ace_unknown_or_missing_template(self):
        stock, template = self.ace_files()
        template.write_bytes(stock + b"# altered")
        with self.assertRaisesRegex(RuntimeError, "differs"):
            self.run_action("install")
        template.unlink()
        with self.assertRaisesRegex(RuntimeError, "Incomplete"):
            self.run_action("install")
        self.assertEqual(pa.EXTRUDER.read_bytes(), stock)

    def test_reject_missing_normal_template(self):
        self.ace_files()
        pa.target_path("extruder_pre_multiace.py").unlink()
        with self.assertRaisesRegex(RuntimeError, "Incomplete"):
            self.run_action("install")
        self.assertFalse(any(self.target.glob("*.snorca-pa-*")))

    def test_repair_ace_template_after_interruption(self):
        stock, template = self.ace_files()
        self.run_action("install")
        template.write_bytes(stock)
        self.assertEqual(self.run_action("status"), "repair 1.97")
        self.assertEqual(self.run_action("install"), "pending-install 1.97")
        self.assertEqual(template.read_bytes(), pa.EXTRUDER.read_bytes())

    def test_ace_template_failure_rolls_back_all_files(self):
        stock, template = self.ace_files()
        original_write = pa.write_atomic
        def fail_template(path, data, metadata):
            if path == template:
                raise OSError("forced template failure")
            original_write(path, data, metadata)
        with patch.object(pa, "write_atomic", side_effect=fail_template):
            with self.assertRaisesRegex(RuntimeError, "Restored"):
                self.run_action("install")
        self.assertEqual(self.run_action("status"), "available 1.97")
        self.assertEqual(template.read_bytes(), stock)
        self.assertEqual(pa.EXTRUDER.read_bytes(), stock)
        for name in ("main.py", "preflight_core.py"):
            self.assertEqual(pa.target_path(name).read_bytes(), (FIXTURES / "1.97" / name).read_bytes())
        self.assertEqual(self.run_action("install"), "pending-install 1.97")

    def test_new_version_ignores_old_version_backup(self):
        self.roundtrip('1.27b')
        self.restarts = 0
        self.roundtrip('1.97')

    def test_detect_custom_or_mismatched_files(self):
        self.stock('1.97')
        (self.target / 'preflight_core.py').write_bytes(b'custom')
        with self.assertRaisesRegex(RuntimeError, 'differs'):
            self.run_action('install')
        self.assertEqual((self.target / 'preflight_core.py').read_bytes(), b'custom')
        self.assertEqual(self.restarts, 0)

    def test_recover_torn_update(self):
        self.stock('1.97')
        self.run_action('install')
        shutil.copyfile(FIXTURES / '1.97/preflight_core.py', self.target / 'preflight_core.py')
        self.assertEqual(self.run_action('status'), 'repair 1.97')
        self.assertEqual(self.run_action('remove'), 'removed')
        self.assertEqual(self.run_action('status'), 'available 1.97')

    def test_recover_after_failed_restart(self):
        self.stock('1.27b')
        with patch.object(pa, 'restart_and_verify', side_effect=[RuntimeError('forced'), None]):
            with self.assertRaisesRegex(RuntimeError, 'Restored'):
                self.run_action('install')
        self.assertEqual(self.run_action('status'), 'available 1.27b')

    def test_recover_interrupted_replacement(self):
        self.stock('1.97')
        actual = pa.write_atomic
        def interrupt(path, data, metadata):
            if path.name == 'preflight_core.py':
                raise OSError('injected')
            actual(path, data, metadata)
        with patch.object(pa, 'write_atomic', side_effect=interrupt):
            with self.assertRaisesRegex(RuntimeError, 'Restored'):
                self.run_action('install')
        self.assertEqual(self.run_action('status'), 'available 1.97')

    def test_foreign_klipper_and_prefs_rejected(self):
        self.stock('1.97')
        pa.EXTRUDER.write_bytes(b"other-build")
        with self.assertRaisesRegex(RuntimeError, "differs"):
            self.run_action("install")
        self.stock("1.97")
        pa.TASK_CONFIG.write_bytes(b"modified")
        with self.assertRaisesRegex(RuntimeError, "preferences"):
            self.run_action("install")
        self.assertFalse((self.target / "main.snorca-pa-1.97-original").exists())

    def test_unknown_and_corrupt_payload(self):
        self.stock('1.97')
        bad = dict(PATCHES)
        bad['1.97'] = bad['1.97'].replace('@@', '@!', 1)
        with self.assertRaises((RuntimeError, IndexError)):
            pa.update('install', bad)
        self.assertEqual(self.run_action('status'), 'available 1.97')

    def test_restore_manually_applied_127_patch(self):
        self.stock('1.27b')
        self.run_action('install')
        (self.target / 'main.snorca-pa-original').unlink()
        self.assertEqual(self.run_action('remove'), 'removed')
        self.assertEqual(self.run_action('status'), 'available 1.27b')

    def test_locked_system_cannot_stage_197(self):
        self.stock('1.97')
        pa.PERSISTENCE.unlink()
        self.assertEqual(self.run_action("status"), "locked-stock 1.97")
        with self.assertRaisesRegex(RuntimeError, "Persistent"):
            self.run_action("install")
        self.assertFalse(any(self.target.glob("*.snorca-pa-*")))

    def test_status_checks_loaded_web_and_klipper(self):
        web = {'status': 'ok'}
        schema = {'components': {'schemas': {'_PreflightPrint': {'properties': {}}}}}
        values = {'api/health': web, 'openapi.json': schema, 'api/version': {'web': '1.97+123'},
                  'printer/info': {'result': {'state': 'ready'}}, 'printer/gcode/help': {'result': {}}}
        with patch.object(pa, 'request', side_effect=lambda port, endpoint: values[endpoint]):
            self.assertTrue(LIVE_MATCHES('1.97', False))
            schema['components']['schemas']['_PreflightPrint']['properties']['flow_cal_heads'] = {}
            self.assertFalse(LIVE_MATCHES('1.97', True))
            self.assertFalse(LIVE_MATCHES('1.97', False))
            values['printer/gcode/help']['result'][pa.KLIPPER_MARKER] = 'Select heads'
            self.assertFalse(LIVE_MATCHES('1.97', True))  # RC1 Klipper is still active.
            values['printer/gcode/help']['result']['SNORCA_CALIBRATE_LOADED_TOOL'] = 'Check loaded tool'
            values['api/snorca/pa-version'] = {'revision': 1}
            self.assertFalse(LIVE_MATCHES('1.97', True))  # RC1 web process is still active.
            values['api/snorca/pa-version'] = {'revision': 2}
            self.assertTrue(LIVE_MATCHES('1.97', True))
            values['api/version']['web'] = '1.27b'
            self.assertFalse(LIVE_MATCHES('1.97', True))
            values['api/version']['web'] = '1.97'
            values['printer/info']['result']['state'] = 'shutdown'
            self.assertFalse(LIVE_MATCHES('1.97', True))

    def test_idle_guard_includes_paused_prints(self):
        value = {'result': {'status': {'print_stats': {'state': 'paused'},
                                      'idle_timeout': {'state': 'Idle'}}}}
        with patch.object(pa, 'request', return_value=value):
            with self.assertRaisesRegex(RuntimeError, 'idle'):
                IDLE()

    def test_busy_and_altered_backup(self):
        self.stock('1.97')
        with patch.object(pa, 'check_idle', side_effect=RuntimeError('busy')):
            with self.assertRaisesRegex(RuntimeError, 'busy'):
                self.run_action('install')
        (self.target / 'preflight_core.snorca-pa-1.97-original').write_text('invalid')
        with self.assertRaisesRegex(RuntimeError, 'backup'):
            self.run_action('install')
        self.assertEqual(self.run_action('status'), 'available 1.97')


if __name__ == '__main__':
    unittest.main()
