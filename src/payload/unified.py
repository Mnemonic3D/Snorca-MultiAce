"""Apply the selected Snorca patches under the same lock used by earlier installers."""
import base64
from contextlib import contextmanager, nullcontext
import fcntl
import hashlib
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
FIRMWARE_LOCK = Path("/run/snorca-firmware.lock")
STOCK_LOCK = Path("/tmp/.system_upgrade.lock")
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
    raise ValueError("This printer uses a managed MultiACE provider. The patch selection on this page supports standalone layouts.")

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

def maintenance_inactive(state):
    mode = state.get('maintenance_mode', False)
    return (type(mode) is bool and mode is False) or (type(mode) is int and mode == 0)

def recognized_screen_component(path, digest):
    if path == HOOK:
        return digest in {SCREEN_HASH[1], LEGACY_HOOK_SHA}
    return path == LIB and (digest in LEGACY_SCREEN_LIBS or digest in {profile[1] for profile in SCREEN_PROFILES.values()})


@contextmanager
def screen_firmware_lock():
    fd = os.open(FIRMWARE_LOCK, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW | os.O_NONBLOCK, 0o600)
    with os.fdopen(fd, "r+b") as lock:
        attrs = os.fstat(lock.fileno())
        if not stat.S_ISREG(attrs.st_mode) or attrs.st_uid != 0 or attrs.st_nlink != 1 or attrs.st_mode & 0o077:
            raise ValueError("Unexpected firmware lock ownership or permissions.")
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


LIB_RELATIVE = Path("usr/local/lib/libace-label.so")
UPPER = Path("/oem/overlay/upper")


def verified_layer_file(root, relative, expected):
    """Open each directory without following symlinks, then hash the opened file."""
    directory_flags = os.O_DIRECTORY | os.O_RDONLY | os.O_NOFOLLOW
    fd = os.open(root, directory_flags)
    try:
        for component in relative.parts[:-1]:
            child = os.open(component, directory_flags, dir_fd=fd)
            os.close(fd)
            fd = child
        with os.fdopen(os.open(relative.name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=fd), "rb") as f:
            before = os.fstat(f.fileno())
            if not stat.S_ISREG(before.st_mode) or before.st_size > 8*1024*1024:
                return None
            if hashlib.sha256(f.read(8*1024*1024 + 1)).hexdigest() != expected:
                return None
            after = os.fstat(f.fileno())
            if before.st_ctime_ns != after.st_ctime_ns or not os.path.samestat(after, os.stat(relative.name, dir_fd=fd, follow_symlinks=False)):
                return None
            return after
    finally:
        os.close(fd)


def overlay_library_identity(mounts, visible, expected, root=Path("/")):
    """Recognize this printer's exact root overlay and its pinned upper file."""
    rows = [line.partition(" - ") for line in mounts.splitlines()]
    if any(not sep or len(left.split()) < 6 or len(right.split()) != 3 for left, sep, right in rows):
        return None
    roots = [right.split() for left, _, right in rows if left.split()[4] == "/"]
    if len(roots) != 1 or roots[0][:2] != ["overlay", "overlay"]:
        return None
    uppers = [opt for opt in roots[0][2].split(",") if opt.startswith("upperdir=")]
    if uppers != ["upperdir=/oem/overlay/upper"]:
        return None
    lib_path = Path("/") / LIB_RELATIVE
    upper_file = UPPER / LIB_RELATIVE
    for left, _, _ in rows:
        point = Path(left.split()[4])
        if point != Path("/") and (point == lib_path or point in lib_path.parents):
            return None
        if point != Path("/oem") and point.is_relative_to("/oem") and (point == upper_file or point in upper_file.parents):
            return None
    try:
        current = verified_layer_file(root, LIB_RELATIVE, expected)
        backing = verified_layer_file(root, upper_file.relative_to("/"), expected)
    except OSError:
        return None
    if current and backing and os.path.samestat(current, visible) and current.st_ino == backing.st_ino:
        return backing
    return None


class Installer:
    def __init__(self, req, pa, gzip):
        self.req, self.pa, self.gzip = req, pa, gzip
        self.steps = []
        self.gzip.profile_version = pa.profile_version

    def progress(self, phase):
        if self.req.get("Progress") and getattr(self, "_phase", None) != phase:
            self._phase = phase
            try:
                print("snorca-patch-phase:" + phase, file=sys.stderr, flush=True)
            except OSError:
                pass

    def base(self):
        data = regular_bytes(self.pa.BACKEND)
        current = self.pa.digest(data)
        for stock, entry in self.req["Receiver"].items():
            if current == entry["result"]:
                data = self.gzip.apply_patch(data, entry["patch"].encode(), stock, reverse=True)
                return data, True
            if current == entry.get("previous_result"):
                data = self.gzip.apply_patch(data, entry["previous_patch"].encode(), stock, reverse=True)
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

    def screen_only_target(self, web_version, gui_digest):
        return (web_version == "2.01+6f11b089"
                and SCREEN_PROFILES.get(gui_digest, (None,))[0] == "ScreenLib220"
                and BUILD_VERSION.is_file() and regular_bytes(BUILD_VERSION).strip() == b"rolling-1721d0f"
                and BUILD_PROFILE.is_file() and regular_bytes(BUILD_PROFILE).strip() == b"extended-decay71")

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
        backing = None
        inspected_overlay = False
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
                            if not current or fields[5].endswith(" (deleted)") or len(dev) != 2:
                                continue
                            mapped = (os.makedev(int(dev[0],16), int(dev[1],16)), int(fields[4]))
                            if mapped == (current.st_dev,current.st_ino):
                                loaded = True
                            elif mapped[1] == current.st_ino and not upgrade:
                                if os.readlink(proc / "ns/mnt") != os.readlink(PROC / "self/ns/mnt"):
                                    continue
                                if not inspected_overlay:
                                    backing = overlay_library_identity((PROC / "self/mountinfo").read_text(), current, expected_lib)
                                    inspected_overlay = True
                                if backing and mapped == (backing.st_dev,backing.st_ino):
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
        result["ScreenOnlyTarget"] = self.screen_only_target(versions["web"], gui_digest)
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

    def verify_backup_directory(self):
        BACKUP.mkdir(mode=0o700, exist_ok=True)
        st = BACKUP.lstat()
        if not stat.S_ISDIR(st.st_mode) or st.st_uid != 0 or st.st_mode & 0o077:
            raise ValueError("Printer backup directory has unexpected ownership or permissions.")

    def backup(self, path):
        self.progress("backup")
        data = regular_bytes(path)
        name = path.name + "-" + self.pa.digest(data)
        self.verify_backup_directory()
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

    def paired_patch_ready(self):
        self.screen_write_ready()
        paused = self.pa.request(7125, "printer/objects/query?pause_resume")["result"]["status"]["pause_resume"]
        if paused["is_paused"] is not False:
            raise ValueError("Resume or cancel the paused print before changing printer patches.")
        health = self.pa.request(7126, "api/health")
        version = self.pa.request(7126, "api/version")["web"]
        if (version != "2.01+6f11b089" or health.get("status") != "ok" or health.get("mock_mode") is not False
                or regular_bytes(BUILD_VERSION).strip() != b"rolling-1721d0f"
                or regular_bytes(BUILD_PROFILE).strip() != b"extended-decay71"):
            raise ValueError("The exact PAXX 1721d0f and live standalone MultiACE 2.01 printer is required.")
        thermal = module("snorca_heaters", self.req["HeaterScript"])
        def require(condition, message):
            if not condition:
                raise ValueError(message)
        thermal.require = require
        thermal.get = lambda url: self.pa.request(7125, url[len(":7125/"):])
        thermal.read_thermal()

    def screen_write_ready(self):
        if os.path.lexists(STOCK_LOCK):
            raise ValueError("A stock firmware update is in progress.")
        for proc in PROC.iterdir():
            if proc.name.isdecimal():
                try:
                    with (proc / "cmdline").open("rb") as f:
                        args = f.read(65536).split(b"\0")
                except (FileNotFoundError, ProcessLookupError):
                    continue
                if any(os.path.basename(a) in (b"systemUpgrade.sh", b"upfileUnpack", b"updateEngine") for a in args):
                    raise ValueError("A stock firmware updater is running.")
        state = self.pa.request(7125, "printer/objects/query?machine_state_manager&print_stats&virtual_sdcard&idle_timeout")["result"]["status"]
        machine = state["machine_state_manager"]
        if (type(machine["main_state"]) is not int or machine["main_state"] != 0 or
                type(machine["action_code"]) is not int or machine["action_code"] != 0 or
                not maintenance_inactive(machine) or
                state["virtual_sdcard"]["is_active"] is not False or
                state["idle_timeout"]["state"] != "Idle" or
                state["print_stats"]["state"] not in ("standby", "complete", "cancelled")):
            raise ValueError("Wait for the printer to leave maintenance or printing and become idle.")
        queue = self.pa.request(7125, "server/job_queue/status")["result"]
        if queue["queued_jobs"] != [] or queue["queue_state"] not in ("ready", "paused"):
            raise ValueError("The printer job queue is busy.")

    def screen(self, install, changes=None, before_replace=None):
        self.progress("screen")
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
                        prior = path.stat()
                        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                            temp = Path(tmp.name)
                            try:
                                os.fchmod(tmp.fileno(), 0o644)
                                tmp.write(data)
                                tmp.flush()
                                os.fsync(tmp.fileno())
                                if changes is not None:
                                    self.screen_write_ready()
                                if before_replace:
                                    before_replace()
                                os.replace(temp, path)
                                if changes is not None:
                                    changes.append((path, os.fstat(tmp.fileno()), data, existing, prior))
                            finally:
                                temp.unlink(missing_ok=True)
                        continue
                if not install:
                    self.backup(path)
                    if before_replace:
                        before_replace()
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
                        if changes is not None:
                            self.screen_write_ready()
                        if before_replace:
                            before_replace()
                        os.link(temp, path)
                        if changes is not None:
                            changes.append((path, os.fstat(tmp.fileno()), data, None, None))
                    finally:
                        temp.unlink()
        verified = self.screen_state()["State"]
        if verified not in (("pending-install", "installed") if install else ("available", "pending-restore")):
            raise ValueError("Screen file verification failed.")

    def install_screen_only(self):
        changes = []
        try:
            self.screen_write_ready()
            self.screen(True, changes)
            self.progress("verify")
            result = self.report()
            if result["Features"]["screen"]["State"] not in ("pending-install", "installed"):
                raise ValueError("The printer did not verify the staged touchscreen files.")
            self.steps.append("Touchscreen ACE labels verified.")
            return result
        except Exception as install_error:
            for path, installed, written, previous, attrs in reversed(changes):
                try:
                    self.screen_write_ready()
                    current = path.lstat()
                    if not os.path.samestat(installed, current) or regular_bytes(path) != written:
                        raise ValueError("The installed file changed during repair.")
                    if previous is None:
                        path.unlink()
                    else:
                        saved = BACKUP / (path.name + "-" + self.pa.digest(previous))
                        if regular_bytes(saved) != previous:
                            raise ValueError("The component backup changed.")
                        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                            staged = Path(tmp.name)
                            try:
                                tmp.write(previous)
                                tmp.flush()
                                os.fchown(tmp.fileno(), attrs.st_uid, attrs.st_gid)
                                os.fchmod(tmp.fileno(), stat.S_IMODE(attrs.st_mode))
                                os.fsync(tmp.fileno())
                                os.replace(staged, path)
                            finally:
                                staged.unlink(missing_ok=True)
                        if regular_bytes(path) != previous:
                            raise ValueError("The recovered touchscreen file failed verification.")
                except Exception as rollback_error:
                    message = f"{install_error} Touchscreen recovery stopped at {path}: {rollback_error}"
                    try:
                        self.verify_backup_directory()
                        with tempfile.NamedTemporaryFile(mode="w", dir=BACKUP, prefix="screen-recovery-",
                                                         suffix=".json", delete=False) as receipt:
                            json.dump({"error":message, "components":[
                                {"path":str(p), "installed_sha256":self.pa.digest(new),
                                 "prior_backup": p.name+"-"+self.pa.digest(old) if old is not None else None}
                                for p, _, new, old, _ in changes]}, receipt)
                            receipt.flush()
                            os.fsync(receipt.fileno())
                        message += f" Recovery details: {receipt.name}."
                    except (OSError, ValueError) as receipt_error:
                        message += f" Could not save recovery details: {receipt_error}."
                    raise RuntimeError(message) from rollback_error
            raise

    def change(self, key, install):
        before_replace = self.paired_patch_ready if self.pa.PLATFORM and self.pa.PLATFORM["version"] == "2.01" else None
        if before_replace:
            before_replace()
        self.pa.check_idle()
        action = "install" if install else "remove"
        self.progress(key)
        if key == "compat":
            self.pa.update(action, self.req["Pressure"], lock=nullcontext, before_replace=before_replace, progress=self.progress)
        elif key == "gzip":
            self.backup(self.pa.BACKEND)
            self.progress("gzip")
            self.gzip.update(action, self.req["Receiver"], lock=nullcontext, before_replace=before_replace)
        elif key == "speed":
            self.backup(self.pa.BACKEND.with_name("post_process_virtual_toolheads.py"))
            self.progress("speed")
            self.pa.update_speed(action, self.req["Speed"], lock=nullcontext, before_replace=before_replace)
        else:
            self.screen(install, before_replace=before_replace)
        self.progress("verify")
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
        if action not in {"install", "restore", "reboot", "screen-only"} or set(keys) - set(FEATURES):
            raise ValueError("Unknown operation or patch.")
        if os.geteuid() != 0 or not self.pa.GUI.is_file():
            raise ValueError("Sign in as root on a Snapmaker U1.")
        if action == "screen-only" and keys:
            raise ValueError("The labels-only operation accepts no additional patches.")
        self.progress("checking")
        # Reject unknown targets before creating the shared firmware lock file.
        self.verify_target()
        paired = action != "screen-only" and self.pa.PLATFORM is not None and self.pa.PLATFORM["version"] == "2.01"
        with (screen_firmware_lock() if action == "screen-only" or paired else nullcontext()), self.pa.firmware_lock():
            self.pa.check_idle()
            if paired:
                self.paired_patch_ready()
            report = self.report()
            self.verify_target()
            if action == "screen-only":
                if not report["ScreenOnlyTarget"]:
                    raise ValueError("Labels-only installation requires PAXX 1721d0f and standalone MultiACE 2.01+6f11b089.")
                if not report["Persistent"] or not report["Idle"]:
                    raise ValueError("Enable persistence in PAXX, restart, and wait for the printer to become idle.")
                if report["Features"]["compat"]["State"] == "unsupported":
                    raise ValueError(report["Features"]["compat"]["Detail"])
                if any(report["Features"][k]["State"].startswith("pending-") for k in FEATURES if k != "screen"):
                    raise ValueError("Finish verifying the previously staged printer patches first.")
                return self.install_screen_only()
            if action == "reboot":
                if not report["Reboot"]:
                    raise ValueError("No verified patch is waiting for reboot.")
                self.pa.check_idle()
                os.sync()
                if paired:
                    self.paired_patch_ready()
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
            had_gzip = features["gzip"]["State"] in ("installed", "pending-install", "upgrade")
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
            self.progress("verify")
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
