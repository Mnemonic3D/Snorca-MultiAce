package main

import (
	"crypto/ecdsa"
	"crypto/ed25519"
	"crypto/elliptic"
	"crypto/rand"
	"errors"
	"golang.org/x/crypto/ssh"
	"golang.org/x/crypto/ssh/knownhosts"
	"net"
	"os"
	"path/filepath"
	"testing"
)

func TestPrinterKeyReviewEligibility(t *testing.T) {
	for algorithm, want := range map[string]bool{
		ssh.KeyAlgoED25519: true, ssh.KeyAlgoECDSA256: true,
		ssh.KeyAlgoRSA: false, ssh.KeyAlgoECDSA384: false, "": false,
	} {
		change := printerKeyChange{Algorithm: algorithm, Presented: "fingerprint"}
		if got := change.canReview(); got != want {
			t.Errorf("%q review=%v, want %v", algorithm, got, want)
		}
		if !want && enrollPrinterKey(change, "SERIAL", "SERIAL", "fingerprint") == nil {
			t.Errorf("enrolled unsupported %q", algorithm)
		}
	}
}

func TestExplicitPrinterKeyRotationECDSA(t *testing.T) {
	for _, name := range []string{"XDG_CONFIG_HOME", "AppData", "HOME", "USERPROFILE"} {
		t.Setenv(name, t.TempDir())
	}
	private, err := ecdsa.GenerateKey(elliptic.P256(), rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	pub, err := ssh.NewPublicKey(&private.PublicKey)
	if err != nil {
		t.Fatal(err)
	}
	fp := ssh.FingerprintSHA256(pub)
	offer := printerKeyChange{"192.0.2.42", "formerly pinned", fp, "", pub.Type()}
	for _, inputs := range [][2]string{{"different serial", fp}, {"SERIAL", "different fingerprint"}} {
		if enrollPrinterKey(offer, "SERIAL", inputs[0], inputs[1]) == nil {
			t.Fatal("accepted mismatched evidence")
		}
	}
	if err := enrollPrinterKey(offer, "SERIAL", "SERIAL", fp); err != nil {
		t.Fatal(err)
	}
}

func TestExplicitPrinterKeyRotation(t *testing.T) {
	home := t.TempDir()
	t.Setenv("HOME", home)
	t.Setenv("USERPROFILE", home)
	t.Setenv("XDG_CONFIG_HOME", home)
	t.Setenv("AppData", home)
	ip := "192.0.2.42"
	host := net.JoinHostPort(ip, "22")
	remote := &net.TCPAddr{IP: net.ParseIP(ip), Port: 22}
	key := func() ssh.PublicKey {
		pub, _, err := ed25519.GenerateKey(rand.Reader)
		if err != nil {
			t.Fatal(err)
		}
		k, err := ssh.NewPublicKey(pub)
		if err != nil {
			t.Fatal(err)
		}
		return k
	}
	old, newKey, third := key(), key(), key()
	dir := filepath.Join(home, ".ssh")
	if err := os.Mkdir(dir, 0700); err != nil {
		t.Fatal(err)
	}
	path := filepath.Join(dir, "known_hosts")
	writeKnown := func(k ssh.PublicKey) {
		if err := os.WriteFile(path, []byte(knownhosts.Line([]string{ip}, k)+"\n"), 0600); err != nil {
			t.Fatal(err)
		}
	}
	writeKnown(old)
	p := newPrinter(t.Logf)
	_, err := p.checkSavedKey(ip, host, remote, newKey)
	var change *printerKeyChange
	if !errors.As(err, &change) {
		t.Fatalf("unapproved replacement: %v", err)
	}
	for _, candidate := range []struct{ s, f string }{{"wrong", change.Presented}, {"SERIAL", "other"}} {
		if enrollPrinterKey(*change, "SERIAL", candidate.s, candidate.f) == nil {
			t.Fatal("accepted bad confirmation")
		}
	}
	if trusted, _ := p.checkSavedKey(ip, host, remote, newKey); trusted {
		t.Fatal("trusted failed enrollment")
	}
	if err = enrollPrinterKey(*change, "SERIAL", "SERIAL", ssh.FingerprintSHA256(newKey)); err != nil {
		t.Fatal(err)
	}
	p = newPrinter(t.Logf)
	if ok, err := p.checkSavedKey(ip, host, remote, newKey); !ok || err != nil {
		t.Fatalf("verified rotation %v", err)
	}
	if ok, _ := p.checkSavedKey(ip, host, remote, old); ok {
		t.Fatal("old key still accepted")
	}
	global, err := os.ReadFile(path)
	if err != nil || string(global) != knownhosts.Line([]string{ip}, old)+"\n" {
		t.Fatal("known_hosts changed")
	}
	before := firmwareSnapshot{Serial: "SERIAL", HostKey: ssh.FingerprintSHA256(old), BootID: "boot1", Slot: "A"}
	after := firmwareSnapshot{Serial: "SERIAL", HostKey: ssh.FingerprintSHA256(newKey), BootID: "boot2", Slot: "B", Build: "rolling-1721d0f", Profile: "extended-decay71", MultiACE: "2.01+6f11b089"}
	if !verifiedFirmwareRotation(ip, before, after) {
		t.Fatal("lost explicitly verified target key")
	}
	wrong := after
	wrong.Serial = "another"
	if verifiedFirmwareRotation(ip, before, wrong) {
		t.Fatal("accepted different printer")
	}
	writeKnown(third)
	if ok, _ := p.checkSavedKey(ip, host, remote, newKey); ok {
		t.Fatal("ignored changed trust baseline")
	}
}

func TestPersistFirmwareSourceBeforePrinterReboot(t *testing.T) {
	home := t.TempDir()
	t.Setenv("HOME", home)
	t.Setenv("USERPROFILE", home)
	t.Setenv("XDG_CONFIG_HOME", home)
	t.Setenv("AppData", home)
	ip := "192.0.2.9"
	gen := func() ssh.PublicKey {
		pub, _, err := ed25519.GenerateKey(rand.Reader)
		if err != nil {
			t.Fatal(err)
		}
		k, err := ssh.NewPublicKey(pub)
		if err != nil {
			t.Fatal(err)
		}
		return k
	}
	original, replacement := gen(), gen()
	p := newPrinter(t.Logf)
	p.accepted[ip] = ssh.FingerprintSHA256(original)
	if err := p.pinFirmwareSource(ip, firmwareSnapshot{Serial: "physical-u1", HostKey: p.accepted[ip]}); err != nil {
		t.Fatal(err)
	}
	restarted := newPrinter(t.Logf)
	remote := &net.TCPAddr{IP: net.ParseIP(ip), Port: 22}
	trusted, err := restarted.checkSavedKey(ip, net.JoinHostPort(ip, "22"), remote, replacement)
	var changed *printerKeyChange
	if trusted || !errors.As(err, &changed) || changed.Previous != p.accepted[ip] {
		t.Fatalf("restarted process did not require verified enrollment: %v", err)
	}
}
