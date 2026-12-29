package main

import (
	"errors"
	"os"
	"path/filepath"
	"strings"
	"syscall"
)

func checkRecoveryVolume(root string) error {
	clean, e := filepath.EvalSymlinks(root)
	if e != nil {
		return e
	}
	if !filepath.IsAbs(root) || clean != root || root == "/" {
		return errors.New("select a folder on an external drive")
	}
	data, e := os.ReadFile("/proc/self/mountinfo")
	if e != nil {
		return e
	}
	unescape := strings.NewReplacer(`\040`, " ", `\011`, "\t", `\012`, "\n", `\134`, "\\")
	// Resolve the most specific mount. A nested filesystem must qualify on its own.
	longest := ""
	dev := ""
	for _, line := range strings.Split(string(data), "\n") {
		fields := strings.Fields(line)
		if len(fields) < 7 {
			continue
		}
		mount := unescape.Replace(fields[4])
		if (mount == root || strings.HasPrefix(root, strings.TrimSuffix(mount, "/")+"/")) && len(mount) > len(longest) {
			longest, dev = mount, fields[2]
		}
	}
	if longest != "" && longest != "/" {
		selected, e := os.Stat(root)
		if e != nil {
			return e
		}
		system, e := os.Stat("/")
		if e != nil {
			return e
		}
		if !selected.IsDir() || selected.Sys().(*syscall.Stat_t).Dev == system.Sys().(*syscall.Stat_t).Dev {
			return errors.New("select a folder on a separate external drive")
		}
		device, e := filepath.EvalSymlinks("/sys/dev/block/" + dev)
		if e != nil {
			return errors.New("external recovery drive identity unavailable")
		}
		external := false
		for dir := device; dir != "/"; dir = filepath.Dir(dir) {
			bus, _ := filepath.EvalSymlinks(filepath.Join(dir, "subsystem"))
			if filepath.Base(bus) == "usb" || filepath.Base(bus) == "mmc" {
				external = true
				break
			}
			removable, _ := os.ReadFile(filepath.Join(dir, "removable"))
			if strings.TrimSpace(string(removable)) == "1" {
				external = true
				break
			}
		}
		if !external {
			return errors.New("select an external recovery drive")
		}
		var fs syscall.Statfs_t
		if e = syscall.Statfs(root, &fs); e != nil {
			return e
		}
		if fs.Bavail*uint64(fs.Bsize) < 128<<20 {
			return errors.New("recovery drive has less than 128 MiB free")
		}
		return nil
	}
	return errors.New("select a folder on a mounted external recovery drive")
}
func makeRecoveryPrivate(dir string) error { return os.Chmod(dir, 0700) }
func verifyRecoveryPrivacy(dir string) error {
	st, e := os.Lstat(dir)
	if e != nil {
		return e
	}
	if !st.IsDir() || st.Mode().Perm() != 0700 || st.Sys().(*syscall.Stat_t).Uid != uint32(os.Geteuid()) {
		return errors.New("recovery directory is not private")
	}
	return nil
}
func syncRecoveryDirectory(dir string) error {
	d, e := os.Open(dir)
	if e != nil {
		return e
	}
	defer d.Close()
	return d.Sync()
}

// The OS releases the lock on process exit. Keep its inode for all later runs.
func withFirmwareRecordLock(dir string, fn func() error) error {
	f, e := os.OpenFile(filepath.Join(dir, ".upload-record.lock"), os.O_CREATE|os.O_RDWR|syscall.O_NOFOLLOW, 0600)
	if e != nil {
		return e
	}
	defer f.Close()
	st, e := f.Stat()
	if e != nil {
		return e
	}
	if !st.Mode().IsRegular() || st.Mode().Perm() != 0600 || st.Sys().(*syscall.Stat_t).Uid != uint32(os.Geteuid()) || st.Sys().(*syscall.Stat_t).Nlink != 1 {
		return errors.New("unsafe firmware reservation lock")
	}
	if e = syscall.Flock(int(f.Fd()), syscall.LOCK_EX); e != nil {
		return e
	}
	return fn()
}
