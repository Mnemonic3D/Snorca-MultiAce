"""Recovery snapshot and cleanup, executed over the pinned SSH session."""
import contextlib
import fcntl
import hashlib
import json
import os
import stat
import sys
import tarfile

TARGET = "97b0d405347b5dac6e8df4af58a2293c875fce0a20d94a533b582b386b3cc3e0"
STAGE = "/userdata/web_upgrade.bin"
LOCK = "/run/snorca-firmware.lock"
CONFIG = "/oem/printer_data/config"
JOURNAL = "/oem/.snorca-patch-backups"
PROVIDER = "/oem/apps/multiace"

def unchanged(st):
    return (st.st_dev, st.st_ino, st.st_size, st.st_mode, st.st_mtime_ns, st.st_ctime_ns)

def dispatch_mark():
    return os.path.join(os.path.dirname(STAGE),".snorca-firmware-attempt-1721d0f")

def archive(output, managed):
    if os.path.lexists(STAGE) or os.path.lexists(dispatch_mark()):
        raise ValueError("The previous firmware upload is still present")
    if not os.path.isfile(CONFIG + "/extended/extended2.cfg") or not os.path.isfile(CONFIG + "/extended/ace.cfg"):
        raise ValueError("Required printer settings are missing")
    for path in ((CONFIG, PROVIDER) if managed else (CONFIG,)):
        if not os.path.isdir(path) or os.path.realpath(path) != path:
            raise ValueError("Expected recovery source is unavailable")
    total = count = 0
    checked = []
    with tarfile.open(fileobj=output, mode="w|gz", dereference=False) as ar:
        def visit(path):
            nonlocal total, count
            st = os.lstat(path)
            checked.append((path, unchanged(st)))
            info = ar.gettarinfo(path, arcname=path.lstrip("/"))
            count += 1
            if count > 200000:
                raise ValueError("Too many recovery entries")
            if stat.S_ISDIR(st.st_mode):
                ar.addfile(info)
                for name in sorted(os.listdir(path)):
                    visit(path + "/" + name)
            elif stat.S_ISLNK(st.st_mode):
                ar.addfile(info)
            elif stat.S_ISREG(st.st_mode):
                # Always include regular data; tarfile may choose a hardlink for later names.
                info.type, info.linkname, info.size = tarfile.REGTYPE, "", st.st_size
                total += st.st_size
                if total > 2 * 1024**3:
                    raise ValueError("Recovery archive exceeds 2 GiB")
                with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK),"rb") as f:
                    if unchanged(os.fstat(f.fileno())) != unchanged(st):
                        raise ValueError("Recovery file changed")
                    ar.addfile(info,f)
            else:
                raise ValueError("Unsupported special file in recovery data")
        for path in (CONFIG, PROVIDER, JOURNAL, "/oem/.printer_data", "/oem/.debug"):
            if os.path.lexists(path):
                if path == JOURNAL and os.path.realpath(path) != path:
                    raise ValueError("Unsafe recovery journal")
                visit(path)
        for path, original in checked:
            if unchanged(os.lstat(path)) != original:
                raise ValueError("Printer files changed during backup; retry")

def read_text(path):
    with open(path, encoding="utf-8") as f:
        return f.read().strip()

def active_reference(st, exclude_fd):
    identity = (st.st_dev, st.st_ino)
    for pid in os.listdir("/proc"):
        if not pid.isdecimal():
            continue
        try:
            for fd in os.listdir("/proc/" + pid + "/fd"):
                if pid == str(os.getpid()) and fd == str(exclude_fd):
                    continue
                try:
                    ref = os.stat("/proc/" + pid + "/fd/" + fd)
                except FileNotFoundError:
                    continue
                if (ref.st_dev, ref.st_ino) == identity:
                    return True
            with open("/proc/" + pid + "/maps") as f:
                for line in f:
                    fields = line.split(None, 5)
                    major,minor = fields[3].split(":")
                    if int(fields[4]) == st.st_ino and os.makedev(int(major,16),int(minor,16)) == st.st_dev:
                        return True
        except (FileNotFoundError, ProcessLookupError):
            continue
    return False

def clean(boot, proof, check_live, target_hash=TARGET, inspect_only=False):
    if read_text("/proc/sys/kernel/random/boot_id") != boot or read_text("/etc/BUILD_PROFILE") != "extended-decay71" or read_text("/etc/BUILD_VERSION") != "rolling-1721d0f":
        raise ValueError("Target firmware identity changed")
    parent = os.path.dirname(STAGE)
    st_parent = os.lstat(parent)
    if not stat.S_ISDIR(st_parent.st_mode) or st_parent.st_uid != 0 or st_parent.st_mode & 0o022:
        return "Preserved staging file: directory ownership or permissions differ"
    with contextlib.ExitStack() as stack:
        # The staging helper uses this same lock while transferring and dispatching.
        lockfd=os.open(LOCK,os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_NONBLOCK,0o600)
        stack.callback(os.close,lockfd)
        st=os.fstat(lockfd)
        if not stat.S_ISREG(st.st_mode) or st.st_uid!=0 or st.st_nlink!=1 or st.st_mode & 0o077:
            raise ValueError("Unexpected firmware lock")
        fcntl.flock(lockfd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        check_live()
        marker=dispatch_mark()
        if not os.path.lexists(marker):
            if not inspect_only and not os.path.lexists(STAGE):
                return "Already clean"
            return "Preserved staging file: firmware dispatch marker missing"
        if inspect_only and not os.path.lexists(STAGE):
            return "Preserved staging file: firmware upload missing"
        retained=[]
        for name in (STAGE,marker):
            if not os.path.lexists(name):
                continue
            st=os.lstat(name)
            if not stat.S_ISREG(st.st_mode) or st.st_uid!=0 or st.st_nlink!=1 or st.st_mode & 0o022:
                return "Preserved staging file: file ownership, link count or permissions differ"
            f=stack.enter_context(os.fdopen(os.open(name,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK),"rb"))
            if name==marker:
                correct=(f.read(66)==(proof+"\n").encode("ascii"))
            else:
                correct=(hashlib.file_digest(f,"sha256").hexdigest()==target_hash)
            if not correct:
                return "Preserved staging file: contents differ"
            if active_reference(st,f.fileno()):
                return "Preserved staging file: file is in use"
            retained.append((name,f,st))
        if any(unchanged(os.lstat(n))!=unchanged(st) or unchanged(os.fstat(f.fileno()))!=unchanged(st) for n,f,st in retained):
            return "Preserved staging file: changed during verification"
        if inspect_only:
            return "Ready"
        dfd=os.open(parent,os.O_RDONLY|os.O_DIRECTORY)
        stack.callback(os.close,dfd)
        for name,f,st in retained:  # Remove marker last, syncing both unlink operations.
            check_live()
            leaf = os.path.basename(name)
            if (not os.path.samestat(os.fstat(dfd), st_parent) or active_reference(st, f.fileno())
                    or unchanged(os.fstat(f.fileno())) != unchanged(st)
                    or unchanged(os.stat(leaf, dir_fd=dfd, follow_symlinks=False)) != unchanged(st)):
                raise ValueError("Staging identity or file use changed before removal")
            os.unlink(leaf, dir_fd=dfd)
            os.fsync(dfd)
        if os.path.lexists(STAGE) or os.path.lexists(marker):
            raise ValueError("Staging removal could not be verified")
    return "Removed verified completed firmware upload"

if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "archive" and sys.argv[2] in ("managed","standalone"):
        archive(sys.stdout.buffer, sys.argv[2] == "managed")
    elif len(sys.argv) == 7 and sys.argv[1] in ("clean","plan-clean"):
        _,action,boot,slot,proof,serial_hash,source_slot=sys.argv
        def check_live():
            current=snapshot()
            motion=get(STATE_URL)["result"]["status"]["machine_state_manager"]
            if (slot not in ("A","B") or source_slot not in ("A","B") or source_slot==slot
                    or current["Slot"]!=slot or current["BootID"]!=boot or current["Build"]!="rolling-1721d0f"
                    or current["Profile"]!="extended-decay71" or current["MultiACE"]!="2.01+6f11b089"
                    or current["Managed"] or hashlib.sha256(current["Serial"].encode()).hexdigest()!=serial_hash
                    or type(motion.get("main_state")) is not int or motion["main_state"]!=0
                    or type(motion.get("action_code")) is not int or motion["action_code"]!=0
                    or type(motion.get("maintenance_mode",False)) not in (int,bool)
                    or motion.get("maintenance_mode",False)!=0 or not stock_inactive()):
                raise ValueError("Boot, firmware, printer identity or update state changed")
            read_thermal()
        print(clean(boot, proof, check_live, inspect_only=action=="plan-clean"))
    else:
        sys.exit(2)
