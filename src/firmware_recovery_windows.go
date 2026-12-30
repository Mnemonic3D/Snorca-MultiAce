package main

import (
	"encoding/binary"
	"errors"
	"golang.org/x/sys/windows"
	"os"
	"path/filepath"
	"strings"
	"unsafe"
)

func checkRecoveryVolume(root string) error {
	vol := filepath.VolumeName(root)
	if len(vol) != 2 || !filepath.IsAbs(root) || strings.EqualFold(vol, os.Getenv("SystemDrive")) {
		return errors.New("select a folder on an external backup drive")
	}
	st, e := os.Stat(root)
	if e != nil {
		return e
	}
	if !st.IsDir() {
		return errors.New("select an external recovery folder")
	}
	for dir := root; ; dir = filepath.Dir(dir) {
		p, err := windows.UTF16PtrFromString(dir)
		if err != nil {
			return err
		}
		a, err := windows.GetFileAttributes(p)
		if err != nil {
			return err
		}
		if a&windows.FILE_ATTRIBUTE_REPARSE_POINT != 0 {
			return errors.New("choose a physical recovery folder without junctions or links")
		}
		if dir == filepath.Dir(dir) {
			break
		}
	}
	rootW, e := windows.UTF16PtrFromString(vol + "\\")
	if e != nil {
		return e
	}
	typ := windows.GetDriveType(rootW)
	if typ != windows.DRIVE_REMOVABLE && typ != windows.DRIVE_FIXED {
		return errors.New("select a local external drive")
	}
	if typ == windows.DRIVE_FIXED {
		dev, _ := windows.UTF16PtrFromString(`\\.\` + vol)
		h, e := windows.CreateFile(dev, 0, windows.FILE_SHARE_READ|windows.FILE_SHARE_WRITE, nil, windows.OPEN_EXISTING, 0, 0)
		if e != nil {
			return e
		}
		var query [12]byte
		var desc [1024]byte
		var n uint32
		e = windows.DeviceIoControl(h, 0x002d1400, &query[0], uint32(len(query)), &desc[0], uint32(len(desc)), &n, nil)
		windows.CloseHandle(h)
		if e != nil {
			return e
		}
		bus := binary.LittleEndian.Uint32(desc[28:32])
		if n < 32 || (bus != 7 && bus != 12 && bus != 13) {
			return errors.New("select a USB or removable backup drive")
		}
	}
	var flags uint32
	if e = windows.GetVolumeInformation(rootW, nil, 0, nil, nil, &flags, nil, 0); e != nil {
		return e
	}
	if flags&windows.FILE_PERSISTENT_ACLS == 0 {
		return errors.New("the external drive needs NTFS access controls to keep printer backups private")
	}
	var free uint64
	if e = windows.GetDiskFreeSpaceEx(rootW, &free, nil, nil); e != nil {
		return e
	}
	if free < 128<<20 {
		return errors.New("recovery drive has less than 128 MiB free")
	}
	return nil
}
func makeRecoveryPrivate(dir string) error {
	u, e := windows.GetCurrentProcessToken().GetTokenUser()
	if e != nil {
		return e
	}
	sd, e := windows.SecurityDescriptorFromString("D:P(A;OICI;FA;;;" + u.User.Sid.String() + ")")
	if e != nil {
		return e
	}
	acl, _, e := sd.DACL()
	if e != nil {
		return e
	}
	return windows.SetNamedSecurityInfo(dir, windows.SE_FILE_OBJECT, windows.DACL_SECURITY_INFORMATION|windows.PROTECTED_DACL_SECURITY_INFORMATION, nil, nil, acl, nil)
}
func verifyRecoveryPrivacy(dir string) error {
	attr, e := windows.UTF16PtrFromString(dir)
	if e != nil {
		return e
	}
	a, e := windows.GetFileAttributes(attr)
	if e != nil {
		return e
	}
	if a&windows.FILE_ATTRIBUTE_REPARSE_POINT != 0 || a&windows.FILE_ATTRIBUTE_DIRECTORY == 0 {
		return errors.New("unsafe recovery directory")
	}
	sd, e := windows.GetNamedSecurityInfo(dir, windows.SE_FILE_OBJECT, windows.DACL_SECURITY_INFORMATION)
	if e != nil {
		return e
	}
	acl, _, e := sd.DACL()
	if e != nil {
		return e
	}
	if acl == nil || acl.AceCount != 1 {
		return errors.New("recovery directory ACL is not private")
	}
	u, e := windows.GetCurrentProcessToken().GetTokenUser()
	if e != nil {
		return e
	}
	var ace *windows.ACCESS_ALLOWED_ACE
	if e = windows.GetAce(acl, 0, &ace); e != nil {
		return e
	}
	if ace.Header.AceType != windows.ACCESS_ALLOWED_ACE_TYPE || ace.Header.AceFlags&3 != 3 || !(*windows.SID)(unsafe.Pointer(&ace.SidStart)).Equals(u.User.Sid) {
		return errors.New("recovery directory ACL is not owner-only")
	}
	return nil
}

// FlushFileBuffers on a directory is unavailable to ordinary Windows users.
// Each data file is flushed before the NTFS receipt is atomically linked.
func syncRecoveryDirectory(dir string) error { return nil }

func withFirmwareRecordLock(dir string, fn func() error) error {
	p, e := windows.UTF16PtrFromString(filepath.Join(dir, ".upload-record.lock"))
	if e != nil {
		return e
	}
	h, e := windows.CreateFile(p, windows.GENERIC_READ|windows.GENERIC_WRITE, windows.FILE_SHARE_READ|windows.FILE_SHARE_WRITE, nil, windows.OPEN_ALWAYS, windows.FILE_FLAG_OPEN_REPARSE_POINT, 0)
	if e != nil {
		return e
	}
	defer windows.CloseHandle(h)
	var info windows.ByHandleFileInformation
	if e = windows.GetFileInformationByHandle(h, &info); e != nil {
		return e
	}
	if info.FileAttributes&(windows.FILE_ATTRIBUTE_REPARSE_POINT|windows.FILE_ATTRIBUTE_DIRECTORY) != 0 || info.NumberOfLinks != 1 {
		return errors.New("unsafe firmware reservation lock")
	}
	var ov windows.Overlapped
	if e = windows.LockFileEx(h, windows.LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &ov); e != nil {
		return e
	}
	defer windows.UnlockFileEx(h, 0, 1, 0, &ov)
	return fn()
}
