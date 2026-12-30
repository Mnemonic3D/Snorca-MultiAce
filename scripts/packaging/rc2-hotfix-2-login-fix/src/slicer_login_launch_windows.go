//go:build windows

package main

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"unsafe"

	"golang.org/x/sys/windows"
	"golang.org/x/sys/windows/registry"
)

func slicerLoginDefaultTarget() string {
	const key = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Snorca MultiAce"
	for _, root := range []registry.Key{registry.LOCAL_MACHINE, registry.CURRENT_USER} {
		for _, view := range []uint32{registry.WOW64_32KEY, registry.WOW64_64KEY} {
			k, e := registry.OpenKey(root, key, registry.QUERY_VALUE|view)
			if e != nil {
				continue
			}
			path, _, e := k.GetStringValue("InstallLocation")
			k.Close()
			if e == nil && path != "" {
				if _, e = os.Stat(filepath.Join(path, "SnorcaMultiAce.exe")); e == nil {
					return path
				}
			}
		}
	}
	return ""
}

type loginShellExecuteInfo struct {
	Size                              uint32
	Mask                              uint32
	Parent                            windows.Handle
	Verb, File, Parameters, Directory *uint16
	Show                              int32
	Instance                          windows.Handle
	IDList                            uintptr
	Class                             *uint16
	HKeyClass                         windows.Handle
	HotKey                            uint32
	Icon                              windows.Handle
	Process                           windows.Handle
}

func slicerLoginRun(target string) (string, error) {
	msg, err := loginApply(target)
	if err == nil || !errors.Is(err, os.ErrPermission) {
		return msg, err
	}
	// Local preflight succeeded; only protected program-folder staging requires elevation.
	executable, e := os.Executable()
	if e != nil {
		return "", fmt.Errorf("Cannot start the administrator confirmation.")
	}
	verb, _ := windows.UTF16PtrFromString("runas")
	file, e := windows.UTF16PtrFromString(executable)
	if e != nil {
		return "", e
	}
	args, e := windows.UTF16PtrFromString(windows.ComposeCommandLine([]string{"--apply-local-login", target}))
	if e != nil {
		return "", e
	}
	var info loginShellExecuteInfo
	info.Size = uint32(unsafe.Sizeof(info))
	info.Mask = 0x40 | 0x100
	info.Verb = verb
	info.File = file
	info.Parameters = args
	info.Show = 1
	proc := windows.NewLazySystemDLL("shell32.dll").NewProc("ShellExecuteExW")
	r, _, _ := proc.Call(uintptr(unsafe.Pointer(&info)))
	if r == 0 || info.Process == 0 {
		return "", fmt.Errorf("Administrator confirmation was cancelled or unavailable. Nothing changed.")
	}
	defer windows.CloseHandle(info.Process)
	if _, e = windows.WaitForSingleObject(info.Process, windows.INFINITE); e != nil {
		return "", fmt.Errorf("Could not confirm the administrator operation.")
	}
	var code uint32
	if e = windows.GetExitCodeProcess(info.Process, &code); e != nil || code != 0 {
		return "", fmt.Errorf("Could not apply the Login Fix. Close Snorca and verify the selected RC2 folder.")
	}
	path := filepath.Join(target, "resources", "web", "flutter_web")
	if loginTree(path, loginManifest(loginNewJSON)) != nil {
		return "", fmt.Errorf("Could not independently verify the installed Login Fix.")
	}
	return "Login Fix installed. Open Snorca again. Original RC2 web files preserved.", nil
}
func runLocalLoginChild(target string) int {
	if strings.TrimSpace(target) == "" {
		return 1
	}
	if _, e := loginApply(target); e != nil {
		return 1
	}
	return 0
}
