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
	"os"
	"path/filepath"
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

func loginTree(root string, m map[string]string) error {
	seen := map[string]bool{}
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
		expect, ok := m[rel]
		if !ok {
			return fmt.Errorf("unexpected file %s", rel)
		}
		actual, err := loginDigest(p)
		if err != nil || actual != expect {
			return fmt.Errorf("changed file %s", rel)
		}
		seen[rel] = true
		return nil
	})
	if err != nil {
		return err
	}
	if len(seen) != len(m) {
		return fmt.Errorf("missing web files")
	}
	return nil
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
	for path, want := range map[string]string{filepath.Join(root, "SnorcaMultiAce.exe"): loginSlicerSHA, filepath.Join(root, "FOrcaSlicer-core.dll"): loginCoreSHA, filepath.Join(base, "snapmaker_control_windows_x64.exe"): loginGatewaySHA} {
		actual, e := loginDigest(path)
		if e != nil || actual != want {
			return "", fmt.Errorf("This is not the exact Windows RC2 installation. Nothing changed.")
		}
	}
	target := filepath.Join(parent, "flutter_web")
	backup := filepath.Join(parent, "flutter_web.rc2-login-backup")
	old, new := loginManifest(loginOldJSON), loginManifest(loginNewJSON)
	if loginTree(target, new) == nil {
		return "Login Fix is already installed.", nil
	}
	if err = loginNotRunning(); err != nil {
		return "", err
	}
	if err = loginTree(target, old); err != nil {
		return "", fmt.Errorf("RC2 web files differ from the released version. Nothing changed.")
	}
	if _, err = os.Lstat(backup); !os.IsNotExist(err) {
		return "", fmt.Errorf("An existing backup needs review. Nothing changed.")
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
	if err = loginTree(target, old); err != nil {
		return "", fmt.Errorf("RC2 files changed during verification; close the slicer and retry.")
	}
	if err = os.Rename(target, backup); err != nil {
		return "", fmt.Errorf("Could not save original web files. Close Snorca and retry.")
	}
	if err = os.Rename(stage, target); err != nil {
		if restore := os.Rename(backup, target); restore != nil {
			return "", fmt.Errorf("Could not restore the original folder; keep the backup and contact support.")
		}
		return "", fmt.Errorf("Could not install the fix. Original files restored.")
	}
	if err = loginTree(target, new); err != nil {
		if move := os.Rename(target, stage); move != nil {
			return "", fmt.Errorf("Could not restore the original folder; keep the backup and contact support.")
		}
		if restore := os.Rename(backup, target); restore != nil {
			return "", fmt.Errorf("Could not restore the original folder; keep the backup and contact support.")
		}
		return "", fmt.Errorf("Installed verification failed. Original files restored.")
	}
	return "Login Fix installed. Open Snorca again. Original RC2 web files preserved.", nil
}
