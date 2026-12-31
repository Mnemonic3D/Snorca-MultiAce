//go:build windows

package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"io/fs"
	"maps"
	"os"
	"path/filepath"
	"sort"
)

//go:embed payload/login/old.json
var loginOldJSON []byte

//go:embed payload/login/new.json
var loginNewJSON []byte

//go:embed payload/login/payload.zip
var loginWebPayload []byte

const loginSlicerSHA = "ccdfbc0276a1be16c341a4d4f5e3341e3be13b59ef84cdd03c1c0828d68b71eb"
const loginCoreSHA = "9a1bfc73b5ed2ceaed7619ef37b44691b42cdf95baba87615f575159bef05ae5"
const loginGatewaySHA = "9a2f909d8f55639f0a513ec08f2af7b9064b1a181161cb104a17885d9f8b4015"

func loginManifest(b []byte) map[string]string {
	var m map[string]string
	if err := json.Unmarshal(b, &m); err != nil || len(m) == 0 {
		panic("invalid embedded manifest")
	}
	return m
}

func loginDigest(path string) (string, error) {
	if err := loginPlain(path); err != nil {
		return "", err
	}
	f, err := os.Open(path)
	if err != nil {
		return "", err
	}
	defer f.Close()
	st, err := f.Stat()
	if err != nil || !st.Mode().IsRegular() {
		return "", fmt.Errorf("not a regular file")
	}
	h := sha256.New()
	if _, err = io.Copy(h, f); err != nil {
		return "", err
	}
	return hex.EncodeToString(h.Sum(nil)), nil
}

// Snapshot every regular file, including obsolete assets left by an in-place upgrade.
func loginSnapshot(root string) (map[string]string, error) {
	seen := map[string]string{}
	err := filepath.WalkDir(root, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if err = loginPlain(p); err != nil {
			return err
		}
		if d.IsDir() {
			return nil
		}
		rel, err := filepath.Rel(root, p)
		if err != nil {
			return err
		}
		rel = filepath.ToSlash(rel)
		actual, err := loginDigest(p)
		if err != nil {
			return fmt.Errorf("cannot verify web file %s", rel)
		}
		seen[rel] = actual
		return nil
	})
	return seen, err
}

func loginRequired(actual, required map[string]string) error {
	// Stable diagnostics; only exact RC2 assets may be repaired.
	paths := make([]string, 0, len(required))
	for rel := range required {
		paths = append(paths, rel)
	}
	sort.Strings(paths)
	for _, rel := range paths {
		got, ok := actual[rel]
		if !ok {
			return fmt.Errorf("missing required file %s", rel)
		}
		if got != required[rel] {
			return fmt.Errorf("changed required file %s", rel)
		}
	}
	return nil
}
func loginTree(root string, m map[string]string) error {
	actual, err := loginSnapshot(root)
	if err != nil {
		return err
	}
	if err = loginRequired(actual, m); err != nil {
		return err
	}
	if len(actual) != len(m) {
		return fmt.Errorf("unexpected web files")
	}
	return nil
}

// Both original RC2 and the exact published Windows Canvas Fix #3 are supported.
func loginVerifyIdentity(root string) error {
	base := filepath.Join(root, "resources")
	for path, want := range map[string]string{
		filepath.Join(root, "SnorcaMultiAce.exe"):                loginSlicerSHA,
		filepath.Join(base, "snapmaker_control_windows_x64.exe"): loginGatewaySHA,
	} {
		actual, err := loginDigest(path)
		if err != nil || actual != want {
			return fmt.Errorf("This is not the exact Windows RC2 installation. Nothing changed.")
		}
	}
	core, err := loginDigest(filepath.Join(root, "FOrcaSlicer-core.dll"))
	if err != nil {
		return fmt.Errorf("Cannot verify RC2 slicer core. Nothing changed.")
	}
	if core == loginCoreSHA {
		return nil
	}
	if core != "0241ba218c0b93279a27a9ce585404038a5d2f9517fb129263c30a43759b0924" {
		return fmt.Errorf("This is not the exact Windows RC2 or Hotfix #3 slicer core. Nothing changed.")
	}
	canvas := filepath.Join(base, "web", "device_canvas")
	if err = loginPlain(canvas); err != nil {
		return fmt.Errorf("Cannot verify Hotfix #3 Device Canvas folder.")
	}
	for name, want := range map[string]string{
		"index.html":       "5ddc920c8b560f04f50be7abb8dc5935b83b02b8b4f9e7b9ceb99f2b9a0ddd5d",
		"live-routes.part": "559812d4fdbf742d367e3bd8852907dc2ffcdf0ac612fc786a1de5ea60d71820",
		"state.js":         "4bc9b50bef37233d0d3883fccaa98ff6758548376aa8a18d9f975c6fb5b1bcdf",
	} {
		actual, e := loginDigest(filepath.Join(canvas, name))
		if e != nil || actual != want {
			return fmt.Errorf("Hotfix #3 Device Canvas files differ. Nothing changed.")
		}
	}
	return nil
}

func loginBackupName(parent string) (string, error) {
	base := filepath.Join(parent, "flutter_web.rc2-login-backup")
	for i := 0; i < 100; i++ {
		target := base
		if i > 0 {
			target = fmt.Sprintf("%s.%d", base, i)
		}
		if _, err := os.Lstat(target); os.IsNotExist(err) {
			return target, nil
		} else if err != nil {
			return "", err
		}
	}
	return "", fmt.Errorf("Too many existing backups; none were overwritten.")
}

func loginUnpack(root string, m map[string]string) error {
	z, err := zip.NewReader(bytes.NewReader(loginWebPayload), int64(len(loginWebPayload)))
	if err != nil {
		return err
	}
	if len(z.File) != len(m) {
		return fmt.Errorf("payload file count")
	}
	seen := map[string]bool{}
	for _, entry := range z.File {
		n := entry.Name
		path := filepath.Join(root, filepath.FromSlash(n))
		rel, err := filepath.Rel(root, path)
		if err != nil || !filepath.IsLocal(filepath.FromSlash(n)) || filepath.ToSlash(rel) != n || entry.FileInfo().IsDir() || !entry.Mode().IsRegular() || seen[n] || m[n] == "" {
			return fmt.Errorf("invalid payload member")
		}
		seen[n] = true
		if err = os.MkdirAll(filepath.Dir(path), 0755); err != nil {
			return err
		}
		r, err := entry.Open()
		if err != nil {
			return err
		}
		f, err := os.OpenFile(path, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0644)
		if err != nil {
			r.Close()
			return err
		}
		_, err = io.Copy(f, io.LimitReader(r, 64<<20))
		r.Close()
		cerr := f.Close()
		if err != nil {
			return err
		}
		if cerr != nil {
			return cerr
		}
	}
	return loginTree(root, m)
}

func loginApply(root string) (string, error) {
	root, err := filepath.Abs(root)
	if err != nil {
		return "", err
	}
	// Never follow a symlink/reparse point, including parent directories.
	for p := root; ; p = filepath.Dir(p) {
		if err = loginPlain(p); err != nil {
			return "", fmt.Errorf("Choose a normal RC2 program folder, not a link.")
		}
		if filepath.Dir(p) == p {
			break
		}
	}
	base := filepath.Join(root, "resources")
	parent := filepath.Join(base, "web")
	for _, p := range []string{base, parent} {
		if err = loginPlain(p); err != nil {
			return "", fmt.Errorf("Choose the folder containing SnorcaMultiAce.exe.")
		}
	}
	if err = loginVerifyIdentity(root); err != nil {
		return "", err
	}
	target := filepath.Join(parent, "flutter_web")
	old, new := loginManifest(loginOldJSON), loginManifest(loginNewJSON)
	before, err := loginSnapshot(target)
	if err != nil {
		return "", fmt.Errorf("Cannot verify RC2 web folder. Nothing changed.")
	}
	newErr := loginRequired(before, new)
	if newErr == nil && len(before) == len(new) {
		return "Login Fix is already installed.", nil
	}
	if err = loginNotRunning(); err != nil {
		return "", err
	}
	oldErr := loginRequired(before, old)
	if oldErr != nil && newErr != nil {
		return "", fmt.Errorf("Required RC2 web file mismatch (%v). Nothing changed. Install RC2 into a clean folder or contact support.", oldErr)
	}
	// Extra regular files are isolated in the untouched backup; none are deleted.
	// All required files must match one complete official manifest, not a mixture.
	backup, err := loginBackupName(parent)
	if err != nil {
		return "", err
	}
	stage, err := os.MkdirTemp(parent, ".login-stage-")
	if err != nil {
		return "", fmt.Errorf("Cannot stage the hotfix in the selected folder: %w", err)
	}
	defer os.RemoveAll(stage)
	if err = loginUnpack(stage, new); err != nil {
		return "", fmt.Errorf("Hotfix payload verification failed: %v", err)
	}
	if err = loginNotRunning(); err != nil {
		return "", err
	}
	if err = loginVerifyIdentity(root); err != nil {
		return "", err
	}
	after, err := loginSnapshot(target)
	if err != nil || !maps.Equal(before, after) {
		return "", fmt.Errorf("RC2 files changed during verification; close the slicer and retry.")
	}
	if err = loginRenameNoReplace(target, backup); err != nil {
		return "", fmt.Errorf("Could not save original web files. Close Snorca and retry.")
	}
	if err = loginRenameNoReplace(stage, target); err != nil {
		if restore := loginRenameNoReplace(backup, target); restore != nil {
			return "", fmt.Errorf("Could not restore the original folder; keep the backup and contact support.")
		}
		return "", fmt.Errorf("Could not install the fix. Original files restored.")
	}
	if verified, e := loginSnapshot(backup); e != nil || !maps.Equal(before, verified) {
		if move := loginRenameNoReplace(target, stage); move != nil {
			return "", fmt.Errorf("Could not restore original web folder; keep the backup and contact support.")
		}
		if restore := loginRenameNoReplace(backup, target); restore != nil {
			return "", fmt.Errorf("Could not restore original web folder; keep the backup and contact support.")
		}
		return "", fmt.Errorf("Backup verification failed. Original files restored.")
	}
	if err = loginTree(target, new); err != nil {
		if move := loginRenameNoReplace(target, stage); move != nil {
			return "", fmt.Errorf("Could not restore the original folder; keep the backup and contact support.")
		}
		if restore := loginRenameNoReplace(backup, target); restore != nil {
			return "", fmt.Errorf("Could not restore the original folder; keep the backup and contact support.")
		}
		return "", fmt.Errorf("Installed verification failed. Original files restored.")
	}
	return "Login Fix installed. Open Snorca again. Original RC2 web files preserved.", nil
}
