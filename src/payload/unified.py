"""Apply the selected Snorca patches under the same lock used by earlier installers."""
import base64
from contextlib import nullcontext
import json
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import types

FEATURES = ("compat", "speed", "gzip", "screen")
SCREEN_GUI = "bd2d80e9084c6709161fd9ca4130f06c57e89b00ffa596bc6c5706c4f1aebda4"
LIB = Path("/usr/local/lib/libace-label.so")
HOOK = Path("/etc/hooks/lmd.d/40-ace-label.sh")
SCREEN_HASH = ("8703a1c8048ecce1a4ccd4575095bf9ac8b444e1471785cc5bcf62e186028402",
               "d1007c4fa31513bebc63f1fdb2a067f27d3e9aa75f2ee81c7350ce9d4e02bff6")
LEGACY_SCREEN_LIBS = {
    "932b3efb6da6b9904cb13e95ab60b745ee1bfd727fe0883935b30a7328440de7",
    "c19c7f679d924119791022fb2d63f40859309a33aa9a82aa2fa07f8bfa019d9a",
    "ecd0f2fd4827961516064ebdc5bfa2e20f6c30c2e74cf380f2864f7d49f8efd4",
}
LEGACY_HOOK_SHA = "1db28192dbb016a935c2aefb817c522054dc4521bb8fab498342b71baa27f0a1"
SCREEN_PROFILES = {
    SCREEN_GUI: ("ScreenLib", SCREEN_HASH[0]),
    "fe4f383c6964e1bb6401685163607aa7ad48361bfaf42a7b31b4c7d95bc32159": ("ScreenLib212", "afc335b687a88e0a604c51fd1263643826b613f2efe378a902897b4cd85959df"),
    "219d268074105446f62aa57b52ecff5de31b784ac1f92514c002838ca921eff8": ("ScreenLib220", "26a2be7825c509a6471b1bb0775bfd4e072a108eb78cdebc94180a30954aefe3"),
}
BACKUP = Path("/oem/.snorca-patch-backups")
PROC = Path("/proc")
BUILD_PROFILE = Path("/etc/BUILD_PROFILE")
BUILD_VERSION = Path("/etc/BUILD_VERSION")
MANAGED_PROVIDER = Path("/oem/apps/multiace/latest")
MANAGED_MARKER = Path("/oem/printer_data/config/extended/multiace/.multiace-managed")


def check_provider_layout():
    if not (MANAGED_MARKER.exists() or MANAGED_PROVIDER.exists() or MANAGED_PROVIDER.is_symlink()):
        return
    if BUILD_PROFILE.is_file() and BUILD_VERSION.is_file() and BUILD_PROFILE.read_text().strip() == "extended-multiace":
        build = BUILD_VERSION.read_text().strip()
        if build == "2.2.0-paxx12-develop-750ff7f":
            raise ValueError("Use the Snorca Multi-Ace Patch Installer 19 RC1 managed edition for PAXX 750ff7f.")
        if build == "2.2.0-paxx12-develop-cf0fc0d":
            raise ValueError("Use the Snorca Multi-Ace managed patch installer for PAXX cf0fc0d.")
    raise ValueError("This printer uses a managed MultiACE provider. This Companion supports standalone layouts.")

def module(name, source):
    result = types.ModuleType(name)
    exec(compile(source, name, "exec"), result.__dict__)
    return result

def feature(state, detail=""):
    return {"State": state, "Detail": detail}

def regular_bytes(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError("Missing or unsupported file: " + path.name)
    return path.read_bytes()

def recognized_screen_component(path, digest):
    if path == HOOK:
        return digest in {SCREEN_HASH[1], LEGACY_HOOK_SHA}
    return path == LIB and (digest in LEGACY_SCREEN_LIBS or digest in {profile[1] for profile in SCREEN_PROFILES.values()})


class Installer:
    def __init__(self, req, pa, gzip):
        self.req, self.pa, self.gzip = req, pa, gzip
        self.steps = []
        self.gzip.profile_version = pa.profile_version

    def base(self):
        data = regular_bytes(self.pa.BACKEND)
        current = self.pa.digest(data)
        for stock, entry in self.req["Receiver"].items():
            if current == entry["result"]:
                data = self.gzip.apply_patch(data, entry["patch"].encode(), stock, reverse=True)
                return data, True
            if current == stock:
                return data, False
        raise ValueError("The backend file does not match a recognized MultiACE build.")

    def verify_target(self):
        check_provider_layout()
        # Optional restore and reboot also require the complete firmware profile.
        # Strip a verified gzip layer in memory before checking the mandatory files.
        data, wrapped = self.base()
        try:
            version, _, _ = self.pa.check_target(main_override=data if wrapped else None)
        except RuntimeError as err:
            raise ValueError("compat: " + str(err)) from err
        running = self.pa.request(7126, "api/version")["web"].split("+", 1)[0]
        if self.pa.profile_version(running) not in self.pa.KLIPPER_RELEASES:
            raise ValueError("Unsupported MultiACE " + running + ". The installed firmware must match a verified profile.")
        if version != self.pa.profile_version(running):
            raise ValueError("The installed files and running MultiACE version differ.")

    def screen_state(self, gui_digest=None):
        if gui_digest is None:
            gui_digest = self.pa.digest(regular_bytes(self.pa.GUI))
        if gui_digest not in SCREEN_PROFILES or not HOOK.parent.is_dir():
            raise ValueError("ACE labels require a recognized touchscreen build.")
        expected_lib = SCREEN_PROFILES[gui_digest][1]
        matches = []
        upgrade = False
        for path, sha in zip((LIB, HOOK), (expected_lib, SCREEN_HASH[1])):
            if not path.exists() and not path.is_symlink():
                matches.append(False)
                continue
            actual = self.pa.digest(regular_bytes(path))
            if actual != sha:
                if recognized_screen_component(path, actual):
                    upgrade = True
                else:
                    raise ValueError("A different screen add-on occupies " + str(path))
            matches.append(True)
        loaded = False
        any_loaded = False
        current = LIB.stat() if LIB.is_file() else None
        for proc in PROC.iterdir():
            if proc.name.isdecimal():
                try:
                    if os.readlink(proc / "exe") == str(self.pa.GUI):
                        for line in (proc / "maps").read_text().splitlines():
                            fields = line.split(None, 5)
                            if len(fields) != 6 or fields[5].removesuffix(" (deleted)") != str(LIB):
                                continue
                            any_loaded = True
                            dev = fields[3].split(":")
                            if (current and not fields[5].endswith(" (deleted)") and len(dev) == 2
                                    and int(dev[0], 16) == os.major(current.st_dev)
                                    and int(dev[1], 16) == os.minor(current.st_dev)
                                    and int(fields[4]) == current.st_ino):
                                loaded = True
                except FileNotFoundError:
                    continue
        if upgrade:
            return feature("upgrade", "A verified older screen component can be updated.")
        if all(matches):
            return feature("installed" if loaded else "pending-install", "Screen files verified. Check the visible ACE labels on the U1.")
        if any(matches):
            return feature("repair", "One of the two screen files is missing.")
        return feature("pending-restore" if any_loaded else "available")

    def status_one(self, key, gui_digest=None):
        try:
            if key == "screen":
                return self.screen_state(gui_digest)
            if key == "compat":
                data, wrapped = self.base()
                state = self.pa.update("status", self.req["Pressure"], main_override=data if wrapped else None)
            elif key == "gzip":
                state = self.gzip.update("status", self.req["Receiver"], lock=nullcontext)
            else:
                state = self.pa.update_speed("status", self.req["Speed"])
            label, version = state.split()
            if version != self.pa.profile_version(self.version):
                raise ValueError("The installed files and running MultiACE version differ.")
            if label.startswith("locked-") and self.req["Action"] != "firmware-inventory":
                return feature("unsupported", "Enable persistence in PAXX and reboot before installing.")
            return feature(label)
        except Exception as err:
            return feature("unsupported", str(err))

    def report(self):
        check_provider_layout()
        result = {"Steps": self.steps, "Features": {}, "Persistent": self.pa.PERSISTENCE.is_file()}
        if os.geteuid() != 0 or not self.pa.GUI.is_file():
            raise ValueError("Sign in as root on a Snapmaker U1.")
        versions = self.pa.request(7126, "api/version")
        self.version = versions["web"].split("+", 1)[0]
        result["Version"] = self.version
        result["Firmware"] = str((versions.get("printer") or {}).get("firmware_version") or "Unknown")
        gui_digest = self.pa.digest(regular_bytes(self.pa.GUI))
        if gui_digest == SCREEN_GUI and BUILD_VERSION.is_file():
            result["Firmware"] = BUILD_VERSION.read_text().strip() or result["Firmware"]
        profile = self.pa.profile_version(self.version)
        if self.pa.PLATFORM is not None and profile != self.pa.PLATFORM["version"]:
            raise ValueError("The running MultiACE version differs from the installed firmware profile.")
        if profile not in self.pa.KLIPPER_RELEASES:
            raise ValueError("Unsupported MultiACE " + self.version + ". The installed firmware must match a verified profile.")
        try:
            self.pa.check_idle()
            result["Idle"] = True
        except Exception as err:
            result["Idle"] = False
            result["IdleDetail"] = str(err)
        for key in FEATURES:
            result["Features"][key] = self.status_one(key, gui_digest)
        result["Reboot"] = (result["Features"]["compat"]["State"] != "unsupported"
                            and any(f["State"].startswith("pending-") for f in result["Features"].values()))
        return result

    def backup(self, path):
        data = regular_bytes(path)
        name = path.name + "-" + self.pa.digest(data)
        BACKUP.mkdir(mode=0o700, exist_ok=True)
        st = BACKUP.lstat()
        if not stat.S_ISDIR(st.st_mode) or st.st_uid != 0 or st.st_mode & 0o077:
            raise ValueError("Printer backup directory has unexpected ownership or permissions.")
        dst = BACKUP / name
        if dst.is_symlink() or dst.exists():
            if regular_bytes(dst) != data:
                raise ValueError("The saved original of " + path.name + " differs.")
            return
        with tempfile.NamedTemporaryFile(dir=BACKUP, delete=False) as tmp:
            temp = Path(tmp.name)
            try:
                tmp.write(data)
                tmp.flush()
                os.fsync(tmp.fileno())
                os.link(temp, dst)
            finally:
                temp.unlink()
        if regular_bytes(dst) != data:
            raise ValueError("Could not verify backup for " + path.name)

    def screen(self, install):
        state = self.screen_state()["State"]
        if state in (("pending-install", "installed") if install else ("available", "pending-restore")):
            return
        gui_digest = self.pa.digest(regular_bytes(self.pa.GUI))
        lib_key, lib_sha = SCREEN_PROFILES[gui_digest]
        payload = [base64.b64decode(self.req[k], validate=True) for k in (lib_key, "ScreenHook")]
        if tuple(map(self.pa.digest, payload)) != (lib_sha, SCREEN_HASH[1]):
            raise ValueError("The embedded screen payload checksum differs.")
        components = [(LIB, payload[0]), (HOOK, payload[1])]
        # Remove or replace the old hook before removing its installed library.
        if not install or (HOOK.is_file() and self.pa.digest(regular_bytes(HOOK)) == LEGACY_HOOK_SHA):
            components.reverse()
        for path, data in components:
            self.pa.check_idle()
            if path.exists() or path.is_symlink():
                existing = regular_bytes(path)
                if existing != data:
                    if not recognized_screen_component(path, self.pa.digest(existing)):
                        raise ValueError("The screen add-on changed during installation.")
                    if install:
                        self.backup(path)
                        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                            temp = Path(tmp.name)
                            try:
                                os.fchmod(tmp.fileno(), 0o644)
                                tmp.write(data)
                                tmp.flush()
                                os.fsync(tmp.fileno())
                                os.replace(temp, path)
                            finally:
                                temp.unlink(missing_ok=True)
                        continue
                if not install:
                    self.backup(path)
                    path.unlink()
            elif install:
                path.parent.mkdir(exist_ok=True)
                with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                    temp = Path(tmp.name)
                    try:
                        os.fchmod(tmp.fileno(), 0o644)
                        tmp.write(data)
                        tmp.flush()
                        os.fsync(tmp.fileno())
                        os.link(temp, path)
                    finally:
                        temp.unlink()
        verified = self.screen_state()["State"]
        if verified not in (("pending-install", "installed") if install else ("available", "pending-restore")):
            raise ValueError("Screen file verification failed.")

    def change(self, key, install):
        self.pa.check_idle()
        action = "install" if install else "remove"
        if key == "compat":
            self.pa.update(action, self.req["Pressure"], lock=nullcontext)
        elif key == "gzip":
            self.backup(self.pa.BACKEND)
            self.gzip.update(action, self.req["Receiver"], lock=nullcontext)
        elif key == "speed":
            self.backup(self.pa.BACKEND.with_name("post_process_virtual_toolheads.py"))
            self.pa.update_speed(action, self.req["Speed"], lock=nullcontext)
        else:
            self.screen(install)
        state = self.status_one(key)
        expected = ("installed", "pending-install") if install else ("available", "pending-restore")
        if state["State"] not in expected:
            raise ValueError("Verification failed for " + key + ": " + str(state))
        self.steps.append(key + " " + state["State"])

    def apply(self, action, keys):
        if action == "firmware-inventory":
            self.verify_target()
            return self.report()
        if action == "status":
            return self.report()
        if action not in {"install", "restore", "reboot"} or set(keys) - set(FEATURES):
            raise ValueError("Unknown operation or patch.")
        if os.geteuid() != 0 or not self.pa.GUI.is_file():
            raise ValueError("Sign in as root on a Snapmaker U1.")
        # Reject unknown targets before creating the shared firmware lock file.
        self.verify_target()
        with self.pa.firmware_lock():
            self.pa.check_idle()
            report = self.report()
            self.verify_target()
            if action == "reboot":
                if not report["Reboot"]:
                    raise ValueError("No verified patch is waiting for reboot.")
                self.pa.check_idle()
                os.sync()
                # The SSH server may close before Python can write its final reply.
                print("snorca-reboot-requested", flush=True)
                subprocess.run(["/sbin/reboot"], timeout=15, check=True)
                return report
            install = action == "install"
            keys = set(keys)
            if install:
                keys.add("compat")
                if not report["Persistent"]:
                    raise ValueError("Enable persistent changes in PAXX and reboot before installing.")
            if not keys:
                raise ValueError("Select a patch to restore.")
            for key in keys:
                if report["Features"][key]["State"] == "unsupported":
                    raise ValueError(key + ": " + report["Features"][key]["Detail"])
            features = report["Features"]
            expected = ("installed", "pending-install") if install else ("available", "pending-restore")
            change = {k for k in keys if features[k]["State"] not in expected}
            # Strip a verified gzip layer before editing PA and reapply it when desired.
            had_gzip = features["gzip"]["State"] in ("installed", "pending-install")
            if "compat" in change:
                _, wrapped = self.base()
                if wrapped and not had_gzip:
                    raise ValueError("The existing compressed receiver could not be verified.")
            remove_outer = had_gzip and ("compat" in change or (not install and "gzip" in change))
            preserve_receiver = remove_outer and (install or "gzip" not in keys)
            try:
                if remove_outer:
                    self.change("gzip", False)
                if "compat" in change:
                    self.change("compat", install)
                if (install and "gzip" in change) or preserve_receiver:
                    self.change("gzip", True)
            except Exception as err:
                if preserve_receiver:
                    try:
                        if not self.base()[1]:
                            self.change("gzip", True)
                            self.steps.append("Reapplied the previous compressed upload option.")
                    except Exception as recovery:
                        raise RuntimeError(f"{err} Compressed uploads were enabled before this change. "
                                           f"Check their status when the printer is idle: {recovery}") from err
                raise
            for key in ("speed", "screen"):
                if key in change:
                    self.change(key, install)
            return self.report()

def run(req):
    pa = module("snorca_pa", req["PressureScript"])
    pa.configure_platform(req)
    pa.configure_job_guard(req["JobGuard"])
    gz = module("snorca_receiver", req["ReceiverScript"])
    installer = Installer(req, pa, gz)
    try:
        return installer.apply(req["Action"], req["Selected"] or [])
    except Exception as err:
        try:
            report = installer.report()
        except Exception:
            report = {"Steps": installer.steps, "Version": getattr(installer, "version", ""), "Features": {}}
        report["Error"] = str(err)
        return report

if __name__ == "__main__":
    print(json.dumps(run(json.load(sys.stdin))))
