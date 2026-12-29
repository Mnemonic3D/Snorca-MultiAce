"""Verify the release Flutter entry points and empty vendor printer destinations."""
import ipaddress
import hashlib
import json
import re
import unittest
import subprocess
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[2]
WEB = ROOT / "resources/web/flutter_web"


class Scripts(HTMLParser):
    def __init__(self):
        super().__init__()
        self.scripts = []

    def handle_starttag(self, tag, attrs):
        attr = dict(attrs)
        if tag == "script" and "src" in attr:
            self.scripts.append(attr["src"])


class ReleaseResources(unittest.TestCase):
    def test_bootstrap_loads_reviewed_release_api(self):
        page = (WEB / "index.html").read_text()
        scripts = Scripts()
        scripts.feed(page)
        bootstrap, = (WEB / name for name in scripts.scripts if name.startswith("flutter_bootstrap."))
        self.assertEqual(bootstrap.name.split(".")[1], hashlib.sha256(bootstrap.read_bytes()).hexdigest()[:16])
        main_name, = re.findall(r'"mainJsPath":"(main\.[a-f0-9]+\.js)"', bootstrap.read_text())
        main = WEB / main_name
        self.assertIn(main_name, page)
        self.assertEqual(main_name.split(".")[1], hashlib.sha256(main.read_bytes()).hexdigest()[:16])
        script = main.read_text()
        self.assertIn('case"dev":throw Error("Development API unavailable in release builds")', script)
        self.assertIn('"https://api.snapmaker.com/api"', script)
        self.assertIn('"https://api.snapmaker.cn/api"', script)
        self.assertNotRegex(script, r'http://[0-9.]+:8100/api')
        self.assertFalse((WEB / "main.dart.js").exists())

    def test_checkout_preserves_hashed_assets_with_windows_line_endings(self):
        if not (ROOT / ".git").exists():
            self.skipTest("Git attributes require a checkout")
        for pattern in ("main.*.js", "flutter_bootstrap.*.js", "index.html", "flutter_overlay.*.js"):
            asset, = WEB.glob(pattern)
            rel = asset.relative_to(ROOT).as_posix()
            git = ["git", "-C", str(ROOT)]
            raw = subprocess.check_output([*git, "cat-file", "blob", "HEAD:" + rel])
            checkout = subprocess.check_output([*git, "-c", "core.autocrlf=true",
                                                "cat-file", "--filters", "HEAD:" + rel])
            self.assertEqual(hashlib.sha256(raw).digest(), hashlib.sha256(checkout).digest(), rel)

    def test_system_profiles_have_no_private_printer_addresses(self):
        checked = 0
        for machine in (ROOT / "resources/profiles").glob("*/machine/*.json"):
            profile = json.loads(machine.read_text(encoding="utf-8-sig"))
            for key in ("print_host", "print_host_webui"):
                value = profile.get(key, "")
                if not value:
                    continue
                host = urlsplit(value if "://" in value else "//" + value).hostname
                try:
                    address = ipaddress.ip_address(host or "")
                except ValueError:
                    continue
                self.assertFalse(address.is_private, f"{machine.name} has a private {key}")
            checked += 1
        self.assertGreater(checked, 100)


if __name__ == "__main__":
    unittest.main()
