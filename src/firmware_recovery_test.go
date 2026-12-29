package main

import (
	"archive/tar"
	"compress/gzip"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
)

func TestFirmwareRecoveryReadbackAndResume(t *testing.T) {
	dir := t.TempDir()
	if err := makeRecoveryPrivate(dir); err != nil {
		t.Fatal(err)
	}
	f, e := os.OpenFile(filepath.Join(dir, recoveryArchive), os.O_EXCL|os.O_CREATE|os.O_WRONLY, 0600)
	if e != nil {
		t.Fatal(e)
	}
	gz := gzip.NewWriter(f)
	arc := tar.NewWriter(gz)
	for _, n := range []string{"oem/printer_data/config/extended/extended2.cfg", "oem/printer_data/config/extended/ace.cfg", "oem/.snorca-patch-backups/19-rc1-managed/journal.json"} {
		if e = arc.WriteHeader(&tar.Header{Name: n, Typeflag: tar.TypeReg, Mode: 0600, Size: 3}); e != nil {
			t.Fatal(e)
		}
		if _, e = arc.Write([]byte("abc")); e != nil {
			t.Fatal(e)
		}
	}
	if e = arc.WriteHeader(&tar.Header{Name: "oem/apps/multiace/latest", Typeflag: tar.TypeSymlink, Mode: 0777, Linkname: "multiace-2.00"}); e != nil {
		t.Fatal(e)
	}
	if e = arc.Close(); e != nil {
		t.Fatal(e)
	}
	if e = gz.Close(); e != nil {
		t.Fatal(e)
	}
	if e = f.Close(); e != nil {
		t.Fatal(e)
	}
	s := firmwareSnapshot{HostKey: "key", Serial: "fixture-device", Build: "2.2.0-paxx12-develop-750ff7f", Profile: "extended-multiace", MultiACE: "2.00+fc2142e0", BootID: "boot1", Slot: "B", Managed: true}
	digest, files, e := inspectRecoveryArchive(filepath.Join(dir, recoveryArchive))
	if e != nil {
		t.Fatal(e)
	}
	rec, _ := json.Marshal(recoveryReceipt{1, s, digest, files})
	if e = writeRecoveryRecord(dir, recoveryManifest, rec); e != nil {
		t.Fatal(e)
	}
	invalid := s
	invalid.HostKey = "different"
	if verifyFirmwareRecovery(dir, invalid) == nil {
		t.Fatal("accepted other printer trust identity")
	}
	prep := s
	prep.Managed = false
	prep.BootID = "boot2"
	// Independent reservations on the same filesystem must have exactly one winner.
	const writers = 12
	results := make(chan string, writers)
	for i := 0; i < writers; i++ {
		go func() { id, _ := markFirmwareUploadAttempt(dir, s, prep); results <- id }()
	}
	var winner string
	wins := 0
	for i := 0; i < writers; i++ {
		if id := <-results; id != "" {
			winner = id
			wins++
		}
	}
	if wins != 1 {
		t.Fatalf("%d concurrent upload reservations succeeded", wins)
	}
	if got, e := firmwareUploadSnapshot(dir, s); e != nil || got != prep {
		t.Fatal(got, e)
	}
	if e = archiveRejectedFirmwareAttempt(dir, s, prep, "00000000000000000000000000000000"); e == nil {
		t.Fatal("another writer cleared active attempt")
	}
	if _, e = markFirmwareUploadAttempt(dir, s, prep); e == nil {
		t.Fatal("duplicate intent permitted")
	}
	if e = archiveRejectedFirmwareAttempt(dir, s, prep, winner); e != nil {
		t.Fatal(e)
	}
	second, e := markFirmwareUploadAttempt(dir, s, prep)
	if e != nil || second == winner {
		t.Fatal("verified rejection did not allow a fresh retry", e)
	}
	if e = archiveRejectedFirmwareAttempt(dir, s, prep, winner); e != nil {
		t.Fatal("prior rejection should be idempotent", e)
	}
	if _, e = markFirmwareUploadAttempt(dir, s, prep); e == nil {
		t.Fatal("delayed prior rejection cleared another attempt")
	}
	prep.BootID = "boot3"
	if _, e = markFirmwareUploadAttempt(dir, s, prep); e == nil {
		t.Fatal("overwrote active intent")
	}
	if e = os.Truncate(filepath.Join(dir, recoveryArchive), 16); e != nil {
		t.Fatal(e)
	}
	if verifyFirmwareRecovery(dir, s) == nil {
		t.Fatal("accepted truncated file")
	}
}

func TestFirmwareRecoveryRequiresSamePrinterAndAlternateTargetBoot(t *testing.T) {
	src := firmwareSnapshot{Serial: "test-u1", HostKey: "original", BootID: "initial", Slot: "B", Managed: true}
	pre := src
	pre.Managed = false
	pre.BootID = "prepared"
	fresh := firmwareSnapshot{Serial: src.Serial, HostKey: "operator-enrolled", Build: "rolling-1721d0f", Profile: "extended-decay71", MultiACE: "2.01+6f11b089", BootID: "target", Slot: "A"}
	if !recoveryTargetIdentity(src, pre, fresh) {
		t.Fatal("exact target boot was refused before explicit key check")
	}
	for _, change := range []func(*firmwareSnapshot){func(s *firmwareSnapshot) { s.Slot = "B" }, func(s *firmwareSnapshot) { s.BootID = pre.BootID }, func(s *firmwareSnapshot) { s.Serial = "other" }, func(s *firmwareSnapshot) { s.Build = "unqualified" }, func(s *firmwareSnapshot) { s.HostKey = "" }} {
		wrong := fresh
		change(&wrong)
		if recoveryTargetIdentity(src, pre, wrong) {
			t.Fatal("mismatch accepted", wrong)
		}
	}
}

func TestGenericDispatchBinding(t *testing.T) {
	pre := firmwareSnapshot{Serial: "fixture-device", BootID: "boot-a", Slot: "A"}
	first := dispatchProof(pre, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")
	if first == firmwareBIN || first == dispatchProof(pre, "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb") {
		t.Fatal("attempts are not distinguished")
	}
	for _, field := range []string{"serial", "boot", "slot"} {
		variant := pre
		switch field {
		case "serial":
			variant.Serial = "other"
		case "boot":
			variant.BootID = "other"
		case "slot":
			variant.Slot = "B"
		}
		if dispatchProof(variant, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") == first {
			t.Fatal("dispatch not bound to " + field)
		}
	}
}

func TestScreenRestartGuidance(t *testing.T) {
	for _, tc := range []struct {
		state   string
		pending bool
	}{{"pending-install", true}, {"pending-restore", true}, {"installed", false}, {"available", false}} {
		r := UnifiedReport{Features: map[string]UnifiedFeature{"screen": {State: tc.state}}}
		if screenRestartPending(r) != tc.pending {
			t.Fatalf("unexpected guidance for %s", tc.state)
		}
	}
}
