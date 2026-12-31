//go:build windows

package main

import (
	"fmt"
	"strings"
	"syscall"
	"unsafe"
)

func loginPlain(path string) error {
	p, e := syscall.UTF16PtrFromString(path)
	if e != nil {
		return e
	}
	a, e := syscall.GetFileAttributes(p)
	if e != nil {
		return e
	}
	if a&syscall.FILE_ATTRIBUTE_REPARSE_POINT != 0 {
		return fmt.Errorf("reparse point")
	}
	return nil
}
func loginNotRunning() error {
	snapshot, e := syscall.CreateToolhelp32Snapshot(syscall.TH32CS_SNAPPROCESS, 0)
	if e != nil {
		return fmt.Errorf("Cannot verify Snorca is closed.")
	}
	defer syscall.CloseHandle(snapshot)
	var p syscall.ProcessEntry32
	p.Size = uint32(unsafe.Sizeof(p))
	e = syscall.Process32First(snapshot, &p)
	for e == nil {
		name := strings.ToLower(syscall.UTF16ToString(p.ExeFile[:]))
		if name == "snorcamultiace.exe" || name == "snapmaker_control_windows_x64.exe" || name == "snapmaker_connection_windows_x64.exe" {
			return fmt.Errorf("Close Snorca Multi-Ace and Snapmaker Control before applying the hotfix.")
		}
		e = syscall.Process32Next(snapshot, &p)
	}
	if e != syscall.ERROR_NO_MORE_FILES {
		return fmt.Errorf("Cannot verify Snorca is closed.")
	}
	return nil
}

// MoveFile refuses to overwrite an existing backup or destination.
func loginRenameNoReplace(from, to string) error {
	a, e := syscall.UTF16PtrFromString(from)
	if e != nil {
		return e
	}
	b, e := syscall.UTF16PtrFromString(to)
	if e != nil {
		return e
	}
	return syscall.MoveFile(a, b)
}
