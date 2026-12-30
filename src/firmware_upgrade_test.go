package main

import (
	"bytes"
	"encoding/binary"
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

func TestFirmwareSSHFrame(t *testing.T) {
	snapshot := firmwareSnapshot{Serial: "frame-fixture", BootID: "fixture"}
	frame, err := firmwareStageCommand(snapshot, "run_stage")
	if err != nil {
		t.Fatal(err)
	}
	size := binary.BigEndian.Uint32(frame.prefix[:4])
	metadata := binary.BigEndian.Uint32(frame.prefix[4:8])
	if len(frame.command) >= 9000 || int(size+metadata)+8 != len(frame.prefix) {
		t.Fatal("incorrect Dropbear frame")
	}
	if !bytes.Equal(frame.prefix[8:8+size], append(append([]byte{}, firmwareProbe...), firmwareStage...)) {
		t.Fatal("incorrect embedded code")
	}
	var decoded firmwareSnapshot
	if err := json.Unmarshal(frame.prefix[8+size:], &decoded); err != nil || decoded != snapshot {
		t.Fatal("incorrect printer identity")
	}
	if _, err := os.Stat("/usr/bin/python3"); err != nil {
		t.Skip("device Python runtime unavailable")
	}
	program := []byte("import os,sys\ndef run_stage(s): sys.stdout.buffer.write(s[\"Serial\"].encode()+os.read(0,1024))")
	meta := frame.prefix[8+size:]
	var input bytes.Buffer
	for _, n := range []uint32{uint32(len(program)), uint32(len(meta))} {
		if err := binary.Write(&input, binary.BigEndian, n); err != nil {
			t.Fatal(err)
		}
	}
	input.Write(program)
	input.Write(meta)
	raw := []byte{0, 255, 13, 10, 0}
	input.Write(raw)
	cmd := exec.Command("/bin/sh", "-c", frame.command)
	cmd.Stdin = &input
	out, err := cmd.Output()
	if err != nil || !bytes.Equal(out, append([]byte(snapshot.Serial), raw...)) {
		t.Fatalf("firmware frame failed: %v", err)
	}
}

func TestFirmwareVersionGates(t *testing.T) {
	s := firmwareSnapshot{Build: migrationOrigin, Profile: "extended-multiace", MultiACE: "2.00+fc2142e0", Managed: true}
	if !supportedFirmwareSource(s) {
		t.Fatal("managed pair rejected")
	}
	s.Managed = false
	if supportedFirmwareSource(s) {
		t.Fatal("missing managed provider marker accepted")
	}
	s.Managed = true
	s.MultiACE = "2.00+foobarbaz"
	if supportedFirmwareSource(s) {
		t.Fatal("unknown provider accepted")
	}
	for _, v := range []string{"2.00+cb9d1305", "1.99+50a9d549", "1.99.1+931800f6"} {
		s = firmwareSnapshot{Build: "2.1.2-paxx12-25", Profile: "extended-decay71", MultiACE: v}
		if !supportedFirmwareSource(s) {
			t.Fatalf("missing %s", v)
		}
		s.MultiACE = v + "-different"
		if supportedFirmwareSource(s) {
			t.Fatal("accepted modified provider")
		}
	}
	s = firmwareSnapshot{Build: "rolling-1721d0f", Profile: "extended-decay71", MultiACE: "2.01+6f11b089"}
	if !s.target() {
		t.Fatal("target rejected")
	}
	s.Managed = true
	if s.target() {
		t.Fatal("wrong layout")
	}
}
func TestRejectDifferentImage(t *testing.T) {
	path := filepath.Join(t.TempDir(), "firmware.bin")
	if err := os.WriteFile(path, []byte("wrong"), 0600); err != nil {
		t.Fatal(err)
	}
	if f, err := prepareImage(path); err == nil {
		f.discard()
		t.Fatal("wrong image accepted")
	}
}
func TestPinnedFirmwareArchive(t *testing.T) {
	path := os.Getenv("SNORCA_TEST_FIRMWARE_ZIP")
	if path == "" {
		t.Skip("publisher archive fixture not set")
	}
	f, err := prepareImage(path)
	if err != nil {
		t.Fatal(err)
	}
	defer f.discard()
	st, err := f.Stat()
	if err != nil || st.Size() != firmwareSize {
		t.Fatal("prepared bytes incomplete")
	}
}

func TestGuardedRestoreFrameIncludesManagedAdapter(t *testing.T) {
	frame, err := firmwareStageCommand(firmwareSnapshot{Managed: true, Build: migrationOrigin}, "guarded_managed_restore")
	if err != nil {
		t.Fatal(err)
	}
	n := binary.BigEndian.Uint32(frame.prefix[:4])
	if n > 262144 || len(frame.command) >= 9000 {
		t.Fatal("managed repair exceeds the device frame limits")
	}
	if _, err := os.Stat("/usr/bin/python3"); err != nil {
		t.Skip("device Python runtime unavailable")
	}
	// Load declarations without invoking the printer entry point.
	cmd := exec.Command("/usr/bin/python3", "-IB", "-c", `import sys
g={"__name__":"snorca_stage"}
exec(sys.stdin.buffer.read(),g)
assert len(g["restore_manifest"]["files"])==11
assert callable(g["managed_adapter"]["inspect_source"]) and callable(g["guarded_managed_restore"])`)
	cmd.Stdin = bytes.NewReader(frame.prefix[8 : 8+n])
	if out, err := cmd.CombinedOutput(); err != nil {
		t.Fatalf("managed adapter did not load: %s %v", out, err)
	}
}
