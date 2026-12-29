package main

import (
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
)

// The two files of the ACE touch-screen label, exactly as released next to install.sh.
// The checksums below are the same ones install.sh checks.

//go:embed payload/libace-label.so
var libFile []byte

//go:embed payload/libace-label-212.so
var libFile212 []byte

//go:embed payload/libace-label-220.so
var libFile220 []byte

//go:embed payload/40-ace-label.sh
var hookFile []byte

const (
	guiSHA  = "bd2d80e9084c6709161fd9ca4130f06c57e89b00ffa596bc6c5706c4f1aebda4" // /usr/bin/gui, PAXX extended firmware 2.0.0 build 24
	libSHA  = "8703a1c8048ecce1a4ccd4575095bf9ac8b444e1471785cc5bcf62e186028402"
	hookSHA = "d1007c4fa31513bebc63f1fdb2a067f27d3e9aa75f2ee81c7350ce9d4e02bff6"

	libDst  = "/usr/local/lib/libace-label.so"
	hookDst = "/etc/hooks/lmd.d/40-ace-label.sh"
	markDst = "/oem/.debug"
	noteDst = "/oem/.ace-label-made-debug" // remembers that this installer (or install.sh) created the marker
)

func sha256hex(b []byte) string {
	s := sha256.Sum256(b)
	return hex.EncodeToString(s[:])
}

// payloadOK reports whether the files built into this program are undamaged.
func payloadOK() (bool, string) {
	if sha256hex(libFile) != libSHA {
		return false, "libace-label.so inside this installer is damaged or changed (checksum does not match)."
	}
	if sha256hex(libFile212) != "afc335b687a88e0a604c51fd1263643826b613f2efe378a902897b4cd85959df" || sha256hex(libFile220) != "26a2be7825c509a6471b1bb0775bfd4e072a108eb78cdebc94180a30954aefe3" {
		return false, "A built-in touchscreen label file is damaged or changed."
	}
	if sha256hex(hookFile) != hookSHA {
		return false, "40-ace-label.sh inside this installer is damaged or changed (checksum does not match)."
	}
	return true, ""
}
