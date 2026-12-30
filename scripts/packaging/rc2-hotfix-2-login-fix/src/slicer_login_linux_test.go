//go:build linux

package main

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestLoginPatchExact(t *testing.T) {
	fixture := os.Getenv("SNORCA_RC2_LOGIN_FIXTURE")
	if fixture == "" {
		t.Skip("set exact verified released AppImage fixture")
	}
	base, err := os.ReadFile(fixture)
	if err != nil || sha256hex(base) != loginLinuxOldSHA {
		t.Fatal("fixture must be exact released RC2")
	}
	if sha256hex(loginLinuxDelta) != loginLinuxDeltaSHA {
		t.Fatal("embedded delta differs")
	}
	patched, err := loginBSPatch(base, loginLinuxDelta, loginLinuxNewSize)
	if err != nil || sha256hex(patched) != loginLinuxNewSHA {
		t.Fatal("delta output differs", err)
	}
	if _, err = loginBSPatch(base, []byte("BAD"), loginLinuxNewSize); err == nil {
		t.Fatal("invalid delta accepted")
	}
	p := filepath.Join(t.TempDir(), "exact.AppImage")
	if err = os.WriteFile(p, base, 0755); err != nil {
		t.Fatal(err)
	}
	if _, err = loginApply(p); err != nil {
		t.Fatal(err)
	}
	if got, _ := loginDigest(p); got != loginLinuxNewSHA {
		t.Fatal("updated SHA differs")
	}
	if got, _ := loginDigest(p + ".rc2-login-backup"); got != loginLinuxOldSHA {
		t.Fatal("backup SHA differs")
	}
	if msg, err := loginApply(p); err != nil || !strings.Contains(msg, "already installed") {
		t.Fatal("idempotent check failed", msg, err)
	}
	if st, err := os.Stat(p); err != nil || st.Mode().Perm() != 0755 {
		t.Fatal("executable permissions changed")
	}
}
func TestLoginWrongPathAndLink(t *testing.T) {
	d := t.TempDir()
	p := filepath.Join(d, "wrong.AppImage")
	original := []byte("unrelated file")
	if e := os.WriteFile(p, original, 0755); e != nil {
		t.Fatal(e)
	}
	if _, e := loginApply(p); e == nil {
		t.Fatal("wrong file accepted")
	}
	if b, _ := os.ReadFile(p); string(b) != string(original) {
		t.Fatal("wrong file mutated")
	}
	l := filepath.Join(d, "link.AppImage")
	if e := os.Symlink(p, l); e != nil {
		t.Fatal(e)
	}
	if _, e := loginApply(l); e == nil {
		t.Fatal("symlink accepted")
	}
}
func TestLoginRunningGuard(t *testing.T) {
	d := t.TempDir()
	p := filepath.Join(d, "SnorcaMultiAce")
	b, e := os.ReadFile("/bin/sleep")
	if e != nil {
		t.Fatal(e)
	}
	if e = os.WriteFile(p, b, 0755); e != nil {
		t.Fatal(e)
	}
	c := exec.Command(p, "30")
	if e = c.Start(); e != nil {
		t.Fatal(e)
	}
	defer func() { _ = c.Process.Kill(); _ = c.Wait() }()
	time.Sleep(30 * time.Millisecond)
	if e = loginNotRunning(); e == nil {
		t.Fatal("active process accepted")
	}
}
