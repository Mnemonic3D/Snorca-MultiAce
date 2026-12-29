"""Patch admission against a simulated native printer state."""
import unittest
from unittest.mock import Mock, patch
import test_screen_only as screen


class PairedActions(unittest.TestCase):
    def setUp(self):
        self.fixture = screen.ScreenOnlyTests()
        self.fixture.setUp()
        self.addCleanup(self.fixture.doCleanups)
        self.i = self.fixture.i
        self.i.pa.PLATFORM = {"version": "2.01"}
        self.i.req["HeaterScript"] = (screen.SOURCE / "firmware-heaters.py").read_text()
        self.paused = False
        self.mock_mode = False
        self.names = ["extruder", "extruder1", "extruder2", "extruder3", "heater_bed", "heater_generic dragonbreath"]
        self.readings = {n:dict(temperature=23, target=0, power=0) for n in self.names}
        native = self.i.pa.request
        def request(port, endpoint):
            if endpoint == "api/health":
                return {"status":"ok", "mock_mode":self.mock_mode}
            if endpoint == "api/version":
                return {"web":"2.01+6f11b089"}
            if endpoint.endswith("?pause_resume"):
                return {"result":{"status":{"pause_resume":{"is_paused":self.paused}}}}
            if endpoint.startswith("printer/objects/query?heaters"):
                return {"result":{"status":{"heaters":{"available_heaters":self.names}, **self.readings}}}
            return native(port, endpoint)
        self.i.pa.request = request
        self.i.change = Mock()
        self.i.base = Mock(return_value=(b"stock", False))

    def action(self, action):
        with patch.object(screen.u.os, "geteuid", return_value=0):
            self.i.apply(action, ["compat"] if action == "restore" else [])

    def rejects(self, diagnostic):
        for action in ("install", "restore", "reboot"):
            with self.subTest(action=action), self.assertRaisesRegex(ValueError, diagnostic):
                self.action(action)
        self.i.change.assert_not_called()

    def test_busy(self):
        with screen.u.screen_firmware_lock(), self.assertRaises(BlockingIOError):
            self.action("install")
        screen.u.STOCK_LOCK.touch()
        self.rejects("firmware update")
        screen.u.STOCK_LOCK.unlink()
        self.fixture.queue = ["pending"]
        self.rejects("queue")
        self.fixture.queue = []
        self.paused = True
        self.rejects("paused")
        self.paused = False
        self.fixture.machine = 6
        self.rejects("maintenance")

    def test_exact_provider_and_heaters(self):
        self.mock_mode = True
        self.rejects("live standalone")
        self.mock_mode = False
        self.names.append("other")
        self.rejects("Unrecognized heater")
        self.names.pop()
        self.readings[self.names[-1]]["power"] = 0.1
        self.rejects("cool")
        self.readings[self.names[-1]]["power"] = 0
        self.action("install")
        self.i.change.assert_called_once_with("compat", True)
        self.names.pop()
        self.i.change.reset_mock()
        self.action("install")
        self.i.change.assert_called_once_with("compat", True)


if __name__ == "__main__":
    unittest.main()
