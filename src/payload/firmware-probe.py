"""Read running identity and print readiness without modifying the printer."""
import hashlib
import json
import os
import sys
import urllib.error
import urllib.request
from pathlib import Path

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None

client = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect)
ENDPOINTS = frozenset({
    ":7125/machine/system_info", ":7125/printer/objects/query?print_stats&virtual_sdcard&idle_timeout",
    ":7125/server/job_queue/status", ":7125/server/info", "/firmware-config/api/status",
    "/multiace/api/version", "/multiace/api/health",
})

def get(path):
    if path not in ENDPOINTS:
        raise ValueError("Unknown printer status endpoint")
    with client.open("http://127.0.0.1" + path, timeout=5) as reply:
        if reply.status != 200:
            raise ValueError("Printer status unavailable")
        data = reply.read(1048577)
        if len(data) > 1048576:
            raise ValueError("Printer status reply too large")
        value = json.loads(data)
        if not isinstance(value, dict):
            raise ValueError("Expected a printer status object")
        return value

def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def read(path):
    return Path(path).read_text().strip()

def displayed_slot(fields):
    value=fields.get("Active Firmware")
    return value if value in ("A","B") else ""


def snapshot():
    product = get(":7125/machine/system_info")["result"]["system_info"]["product_info"]
    require(product["machine_type"] == "Snapmaker U1" and product["serial_number"], "Unknown printer identity")
    state = get(":7125/printer/objects/query?print_stats&virtual_sdcard&idle_timeout")["result"]["status"]
    require(state["print_stats"]["state"] in ("standby", "complete", "cancelled") and state["virtual_sdcard"]["is_active"] is False and state["idle_timeout"]["state"] == "Idle", "Waiting for an idle printer")
    queue = get(":7125/server/job_queue/status")["result"]
    require(queue["queued_jobs"] == [] and queue["queue_state"] in ("paused", "ready"), "Check the print queue")
    require(get(":7125/server/info")["result"]["klippy_state"] == "ready", "Waiting for Klipper")
    fields = {i["label"]: i["value"] for i in get("/firmware-config/api/status")["version"]["items"]}
    build, profile, reported_slot = fields["Version"], fields["Profile"], displayed_slot(fields)
    require(profile == read("/etc/BUILD_PROFILE") and build == read("/etc/FULLVERSION"), "Firmware identity mismatch")
    slot=proven_running_slot()
    marker = os.path.lexists("/oem/printer_data/config/extended/multiace/.multiace-managed")
    mounts = read("/proc/self/mountinfo")
    managed = marker or any("/oem/apps/multiace/" in line or "/multiace-2.00/" in line for line in mounts.splitlines())
    try:
        version = get("/multiace/api/version")["web"]
        require(get("/multiace/api/health")["mock_mode"] is False, "Cannot verify a live MultiACE provider")
    except urllib.error.HTTPError as exc:
        if exc.code not in (404, 502, 503) or managed or profile != "extended-multiace":
            raise
        version = ""
    if build == "rolling-1721d0f":
        expected = {
            "/usr/bin/gui": "219d268074105446f62aa57b52ecff5de31b784ac1f92514c002838ca921eff8",
            "/home/lava/klipper/klippy/extras/ace.py": "dd8429ab7be525a62a02a18124d6e9694b5e56acc5b184019f88c85582dd4706",
            "/home/lava/klipper/klippy/extras/print_task_config.py": "7136fa5a4c5a09533f9f2b765c3c17bcfbb9d63fe43eb108679fc1eb4f088004",
        }
        for name, digest in expected.items():
            path = Path(name)
            require(not path.is_symlink() and path.is_file(), "Unexpected target file: " + name)
            with path.open("rb") as f:
                require(hashlib.file_digest(f,"sha256").hexdigest() == digest, "Different target file: " + name)
    return dict(Serial=product["serial_number"], Build=build, Profile=profile, MultiACE=version, BootID=read("/proc/sys/kernel/random/boot_id"), Slot=slot, ReportedSlot=reported_slot, Managed=managed)

if __name__ == "__main__":
    try:
        print(json.dumps(snapshot()))
    except Exception as exc:
        print(str(exc)[:250])
        sys.exit(1)
