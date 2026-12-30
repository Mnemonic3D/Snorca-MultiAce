//go:build linux

package main

import (
	"bytes"
	"compress/bzip2"
	"crypto/sha256"
	_ "embed"
	"encoding/binary"
	"encoding/hex"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"

	"golang.org/x/sys/unix"
)

//go:embed payload/login/linux.bsdiff
var loginLinuxDelta []byte

const loginLinuxOldSHA = "1ed511c6f917a67fb3e7c3ab400b491c9016730c2770d027e2a985939b353ba4"
const loginLinuxNewSHA = "e71e9a5b1f7ea832a2be6f190a2374ba3b4fa0b79c137fcca662187a67a14bc9"
const loginLinuxDeltaSHA = "eacad8d3513ef78c142adb1e1bf95eddfac436e49ea4b635315676fe65bdc403"

func loginDigest(path string) (string, error) {
	f, e := os.Open(path)
	if e != nil {
		return "", e
	}
	defer f.Close()
	h := sha256.New()
	if _, e = io.Copy(h, f); e != nil {
		return "", e
	}
	return hex.EncodeToString(h.Sum(nil)), nil
}
func loginNotRunning() error {
	entries, e := os.ReadDir("/proc")
	if e != nil {
		return fmt.Errorf("Cannot verify Snorca is closed.")
	}
	for _, p := range entries {
		if !p.IsDir() || p.Name() == fmt.Sprint(os.Getpid()) {
			continue
		}
		b, e := os.ReadFile(filepath.Join("/proc", p.Name(), "comm"))
		if e != nil {
			continue
		}
		name := strings.ToLower(strings.TrimSpace(string(b)))
		if name == "snorcamultiace" || strings.HasPrefix(name, "snorca_multiace") || strings.HasPrefix(name, "snapmaker_contr") || strings.HasPrefix(name, "snapmaker_conne") {
			return fmt.Errorf("Close Snorca Multi-Ace and Snapmaker Control before applying the hotfix.")
		}
	}
	return nil
}
func loginReadInt(r io.Reader) (int64, error) {
	var b [8]byte
	if _, e := io.ReadFull(r, b[:]); e != nil {
		return 0, e
	}
	v := binary.LittleEndian.Uint64(b[:])
	n := int64(v & 0x7fffffffffffffff)
	if v>>63 != 0 {
		return -n, nil
	}
	return n, nil
}

// loginBSPatch accepts only a bounded BSDIFF40 stream. Both package identities
// and the embedded delta itself are verified by the caller.
func loginBSPatch(old, patch []byte, expectedSize int64) ([]byte, error) {
	if len(patch) < 32 || string(patch[:8]) != "BSDIFF40" {
		return nil, fmt.Errorf("Invalid login patch")
	}
	header := bytes.NewReader(patch[8:32])
	ctrl, e := loginReadInt(header)
	if e != nil {
		return nil, e
	}
	diff, e := loginReadInt(header)
	if e != nil {
		return nil, e
	}
	size, e := loginReadInt(header)
	l := int64(len(patch))
	if e != nil || ctrl < 0 || diff < 0 || ctrl > l-32 || diff > l-32-ctrl || size != expectedSize || size <= 0 || size > 200<<20 {
		return nil, fmt.Errorf("Invalid login patch sizes")
	}
	c := bzip2.NewReader(bytes.NewReader(patch[32 : 32+ctrl]))
	d := bzip2.NewReader(bytes.NewReader(patch[32+ctrl : 32+ctrl+diff]))
	x := bzip2.NewReader(bytes.NewReader(patch[32+ctrl+diff:]))
	out := make([]byte, size)
	var op, np int64
	for step := 0; np < size; step++ {
		if step >= 1_000_000 {
			return nil, fmt.Errorf("Login patch has too many blocks")
		}
		a, e := loginReadInt(c)
		if e != nil {
			return nil, e
		}
		b, e := loginReadInt(c)
		if e != nil {
			return nil, e
		}
		z, e := loginReadInt(c)
		if e != nil || a < 0 || b < 0 || a > size-np || b > size-np-a || op < -200<<20 || op > 400<<20 || z < -400<<20 || z > 400<<20 {
			return nil, fmt.Errorf("Invalid login patch block")
		}
		if _, e = io.ReadFull(d, out[np:np+a]); e != nil {
			return nil, e
		}
		for i := int64(0); i < a; i++ {
			if op+i >= 0 && op+i < int64(len(old)) {
				out[np+i] += old[op+i]
			}
		}
		np += a
		op += a
		if _, e = io.ReadFull(x, out[np:np+b]); e != nil {
			return nil, e
		}
		np += b
		op += z
	}
	return out, nil
}
func slicerLoginDefaultTarget() string             { return "" }
func slicerLoginRun(target string) (string, error) { return loginApply(target) }
func loginApply(path string) (string, error) {
	path, e := filepath.Abs(path)
	if e != nil {
		return "", e
	}
	if !strings.HasSuffix(strings.ToLower(path), ".appimage") {
		return "", fmt.Errorf("Choose the exact RC2 Linux AppImage file. Nothing changed.")
	}
	for p := path; ; p = filepath.Dir(p) {
		st, e := os.Lstat(p)
		if e != nil || st.Mode()&os.ModeSymlink != 0 {
			return "", fmt.Errorf("Choose a normal RC2 AppImage, not a link. Nothing changed.")
		}
		if filepath.Dir(p) == p {
			break
		}
	}
	info, e := os.Lstat(path)
	if e != nil || !info.Mode().IsRegular() || info.Size() > 200<<20 {
		return "", fmt.Errorf("Choose the exact RC2 Linux AppImage. Nothing changed.")
	}
	original, e := os.ReadFile(path)
	if e != nil {
		return "", fmt.Errorf("Could not read the selected AppImage.")
	}
	sha := sha256hex(original)
	if sha == loginLinuxNewSHA {
		return "Login Fix is already installed.", nil
	}
	if sha != loginLinuxOldSHA {
		return "", fmt.Errorf("This is not the exact released RC2 Linux AppImage. Nothing changed.")
	}
	if e = loginNotRunning(); e != nil {
		return "", e
	}
	if sha256hex(loginLinuxDelta) != loginLinuxDeltaSHA {
		return "", fmt.Errorf("Built-in login patch is damaged. Nothing changed.")
	}
	// BSDIFF header's output size is fixed by the verified release artifact.
	updated, e := loginBSPatch(original, loginLinuxDelta, loginLinuxNewSize)
	if e != nil || sha256hex(updated) != loginLinuxNewSHA {
		return "", fmt.Errorf("Could not verify the updated AppImage. Nothing changed.")
	}
	backup := path + ".rc2-login-backup"
	if _, e = os.Lstat(backup); !os.IsNotExist(e) {
		return "", fmt.Errorf("An existing backup needs review. Nothing changed.")
	}
	stage, e := os.CreateTemp(filepath.Dir(path), ".rc2-login-stage-")
	if e != nil {
		return "", fmt.Errorf("Cannot write beside the selected AppImage. Choose a writable folder.")
	}
	name := stage.Name()
	defer os.Remove(name)
	if _, e = stage.Write(updated); e == nil {
		e = stage.Chmod(info.Mode().Perm())
	}
	if e == nil {
		e = stage.Sync()
	}
	ce := stage.Close()
	if e == nil {
		e = ce
	}
	if e != nil {
		return "", fmt.Errorf("Could not stage the updated AppImage. Nothing changed.")
	}
	actual, e := loginDigest(name)
	if e != nil || actual != loginLinuxNewSHA {
		return "", fmt.Errorf("Staged AppImage did not verify. Nothing changed.")
	}
	if e = loginNotRunning(); e != nil {
		return "", e
	}
	current, e := os.Lstat(path)
	if e != nil || !os.SameFile(info, current) || current.Size() != info.Size() {
		return "", fmt.Errorf("Selected AppImage changed. Nothing changed.")
	}
	if sha, e = loginDigest(path); e != nil || sha != loginLinuxOldSHA {
		return "", fmt.Errorf("Selected AppImage changed. Nothing changed.")
	}
	if e = unix.Renameat2(unix.AT_FDCWD, path, unix.AT_FDCWD, backup, unix.RENAME_NOREPLACE); e != nil {
		return "", fmt.Errorf("Could not preserve the original AppImage. Nothing changed.")
	}
	if e = unix.Renameat2(unix.AT_FDCWD, name, unix.AT_FDCWD, path, unix.RENAME_NOREPLACE); e != nil {
		if r := unix.Renameat2(unix.AT_FDCWD, backup, unix.AT_FDCWD, path, unix.RENAME_NOREPLACE); r != nil {
			return "", fmt.Errorf("Could not restore original AppImage. Keep its backup and contact support.")
		}
		return "", fmt.Errorf("Could not install the fix. Original AppImage restored.")
	}
	if actual, e = loginDigest(path); e != nil || actual != loginLinuxNewSHA {
		if r := unix.Renameat2(unix.AT_FDCWD, path, unix.AT_FDCWD, name, unix.RENAME_NOREPLACE); r != nil {
			return "", fmt.Errorf("Verification failed. Keep the original backup and contact support.")
		}
		if r := unix.Renameat2(unix.AT_FDCWD, backup, unix.AT_FDCWD, path, unix.RENAME_NOREPLACE); r != nil {
			return "", fmt.Errorf("Verification failed. Keep the original backup and contact support.")
		}
		return "", fmt.Errorf("Installed verification failed. Original AppImage restored.")
	}
	return "Login Fix installed. Open the same AppImage again. Original RC2 AppImage preserved beside it.", nil
}

const loginLinuxNewSize = 143723000

func runLocalLoginChild(target string) int { return 1 } // Only Windows needs a per-operation elevated child.
