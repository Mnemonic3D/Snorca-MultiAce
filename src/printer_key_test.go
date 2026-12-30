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
	"strings"
	"testing"
	"time"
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
	offer := printerKeyChange{Address: "192.0.2.42", Previous: "formerly pinned", Presented: fp, Algorithm: pub.Type()}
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

func TestKnownComputerKeyPreferenceAndSafeRotation(t *testing.T) {
	home := t.TempDir()
	for _, name := range []string{"HOME", "USERPROFILE", "XDG_CONFIG_HOME", "AppData"} {
		t.Setenv(name, home)
	}
	ip := "192.0.2.42"
	host := net.JoinHostPort(ip, "22")
	remote := &net.TCPAddr{IP: net.ParseIP(ip), Port: 22}
	genED := func() ssh.Signer {
		_, secret, e := ed25519.GenerateKey(rand.Reader)
		if e != nil {
			t.Fatal(e)
		}
		key, e := ssh.NewSignerFromKey(secret)
		if e != nil {
			t.Fatal(e)
		}
		return key
	}
	genEC := func() ssh.Signer {
		secret, e := ecdsa.GenerateKey(elliptic.P256(), rand.Reader)
		if e != nil {
			t.Fatal(e)
		}
		key, e := ssh.NewSignerFromKey(secret)
		if e != nil {
			t.Fatal(e)
		}
		return key
	}
	old, ed, ec, third := genEC(), genED(), genEC(), genED()
	dir := filepath.Join(home, ".ssh")
	if e := os.Mkdir(dir, 0700); e != nil {
		t.Fatal(e)
	}
	knownPath := filepath.Join(dir, "known_hosts")
	writeKnown := func(keys ...ssh.Signer) {
		var lines []string
		for _, k := range keys {
			lines = append(lines, knownhosts.Line([]string{ip}, k.PublicKey()))
		}
		if e := os.WriteFile(knownPath, []byte(strings.Join(lines, "\n")+"\n"), 0600); e != nil {
			t.Fatal(e)
		}
	}
	if preferredPrinterKeyAlgorithms(ip) != nil {
		t.Fatal("changed default preference without saved computer key")
	}
	// Real dual-key SSH negotiation in a loopback-only fixture. No auth payload or commands.
	offered := func(algos []string) string {
		ln, e := net.Listen("tcp", "127.0.0.1:0")
		if e != nil {
			t.Fatal(e)
		}
		defer ln.Close()
		server := &ssh.ServerConfig{NoClientAuth: true}
		server.AddHostKey(ec)
		server.AddHostKey(ed)
		done := make(chan struct{})
		go func() {
			defer close(done)
			conn, e := ln.Accept()
			if e != nil {
				return
			}
			defer conn.Close()
			conn.SetDeadline(time.Now().Add(4 * time.Second))
			sc, _, _, e := ssh.NewServerConn(conn, server)
			if e == nil {
				sc.Close()
			}
		}()
		conn, e := net.DialTimeout("tcp", ln.Addr().String(), 2*time.Second)
		if e != nil {
			t.Fatal(e)
		}
		defer conn.Close()
		conn.SetDeadline(time.Now().Add(4 * time.Second))
		typ := ""
		config := &ssh.ClientConfig{User: "fixture", HostKeyAlgorithms: algos, HostKeyCallback: func(_ string, _ net.Addr, k ssh.PublicKey) error {
			typ = k.Type()
			return errors.New("fixture stops before authentication")
		}}
		if _, _, _, e = ssh.NewClientConn(conn, ln.Addr().String(), config); e == nil {
			t.Fatal("fixture unexpectedly authenticated")
		}
		<-done
		return typ
	}
	if got := offered(nil); got != ssh.KeyAlgoECDSA256 {
		t.Fatalf("baseline dual key negotiated %s", got)
	}
	// Installer remembers the old printer identity. User's OS independently
	// stores the new printer's ED25519 key. Negotiation now agrees with it.
	installer := newPrinter(t.Logf)
	installer.accepted[ip] = ssh.FingerprintSHA256(old.PublicKey())
	if e := installer.pinFirmwareSource(ip, firmwareSnapshot{Serial: "fixture-u1", HostKey: installer.accepted[ip]}); e != nil {
		t.Fatal(e)
	}
	writeKnown(ed)
	algorithms := preferredPrinterKeyAlgorithms(ip)
	if len(algorithms) == 0 || algorithms[0] != ssh.KeyAlgoED25519 || offered(algorithms) != ssh.KeyAlgoED25519 {
		t.Fatal("did not prefer exact saved computer key type")
	}
	if ok, e := installer.checkSavedKey(ip, host, remote, ed.PublicKey()); ok || e == nil {
		t.Fatal("silently accepted changed installer key")
	} else {
		var change *printerKeyChange
		if !errors.As(e, &change) || !change.computerTrustCurrent() || change.priorSerial != "fixture-u1" {
			t.Fatal("exact OS trust or saved physical serial missing")
		}
		if change.verificationProblem("fixture-u1", "wrong", "") != "The serial number does not match the printer label." {
			t.Fatal("wrong serial diagnostics")
		}
		if change.verificationProblem("fixture-u1", "fixture-u1", ssh.FingerprintSHA256(ec.PublicKey())) == "" {
			t.Fatal("accepted other algorithm's fingerprint")
		}
		if change.verificationProblem("fixture-u1", "fixture-u1", "") != "" {
			t.Fatal("exact OS key and prior serial did not allow nontechnical confirmation")
		}
		// Local trust changes while the dialog is open: refuse and preserve pin.
		writeKnown(third)
		if change.computerTrustCurrent() || enrollPrinterKey(*change, "fixture-u1", "fixture-u1", "") == nil {
			t.Fatal("accepted removed/replaced local trust")
		}
		writeKnown(ed)
		before, _ := os.ReadFile(knownPath)
		if e := enrollPrinterKey(*change, "fixture-u1", "fixture-u1", ""); e != nil {
			t.Fatal(e)
		}
		after, _ := os.ReadFile(knownPath)
		if string(before) != string(after) {
			t.Fatal("mutated OS trust store")
		}
	}
	// Subsequent ordinary reconnect is automatic, but another unknown key isn't.
	fresh := newPrinter(t.Logf)
	if ok, e := fresh.checkSavedKey(ip, host, remote, ed.PublicKey()); !ok || e != nil {
		t.Fatal("verified reconnect failed")
	}
	if ok, e := fresh.checkSavedKey(ip, host, remote, third.PublicKey()); ok || e == nil {
		t.Fatal("unknown key accepted")
	}
	writeKnown(ec, ed)
	if got := preferredPrinterKeyAlgorithms(ip); len(got) == 0 || got[0] != ssh.KeyAlgoED25519 {
		t.Fatal("prior exact pinned key not preferred")
	}
	// A computer entry for a different address must not affect negotiation.
	if got := preferredPrinterKeyAlgorithms("192.0.2.9"); got != nil {
		t.Fatal("cross-address trust preference")
	}
}
