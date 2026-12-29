package main

import (
	"archive/zip"
	"io"
	"os"
	"path/filepath"
	"testing"
)

func TestPinnedMemberBounds(t *testing.T) {
	path := os.Getenv("SNORCA_TEST_FIRMWARE_ZIP")
	if path == "" {
		t.Skip("publisher archive fixture not set")
	}
	archive, err := zip.OpenReader(path)
	if err != nil {
		t.Fatal(err)
	}
	defer archive.Close()
	var member *zip.File
	for _, f := range archive.File {
		if f.Name == "firmware.bin" {
			member = f
			break
		}
	}
	if member == nil {
		t.Fatal("publisher ZIP has no firmware.bin")
	}
	offset, err := member.DataOffset()
	if err != nil || offset != firmwareZIPMemberOffset || member.Method != zip.Deflate ||
		member.CompressedSize64 != uint64(firmwareZIPCompressedSize) || member.UncompressedSize64 != uint64(firmwareSize) {
		t.Fatalf("publisher member differs from the verified bounds: offset=%d error=%v", offset, err)
	}
	img, err := prepareImage(path)
	if err != nil {
		t.Fatal(err)
	}
	defer img.discard()

	source, err := os.Open(path)
	if err != nil {
		t.Fatal(err)
	}
	defer source.Close()
	corrupt := filepath.Join(t.TempDir(), "other.zip")
	dst, err := os.Create(corrupt)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := io.Copy(dst, source); err != nil {
		t.Fatal(err)
	}
	// A same-size change outside the firmware member still invalidates the entire ZIP.
	if _, err := dst.WriteAt([]byte{0xff}, firmwareZIPSize-1); err != nil {
		t.Fatal(err)
	}
	if err := dst.Close(); err != nil {
		t.Fatal(err)
	}
	reject := func() {
		t.Helper()
		if img, err := prepareImage(corrupt); err == nil {
			img.discard()
			t.Fatal("accepted an untrusted archive")
		}
	}
	reject()
	if err := os.Truncate(corrupt, firmwareZIPSize-1); err != nil {
		t.Fatal(err)
	}
	reject()
	if err := os.WriteFile(corrupt, []byte("unrelated package"), 0600); err != nil {
		t.Fatal(err)
	}
	reject()
}
