package main

import (
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"golang.org/x/crypto/ssh"
	"golang.org/x/crypto/ssh/knownhosts"
)

// A replacement is scoped to the printer address and the known_hosts entries
// reviewed at enrollment. A subsequent change requires another decision.
type printerKeyRecord struct{ Address, Serial, Fingerprint, KnownKeys, Previous string }
type printerKeyChange struct {
	Address, Previous, Presented, KnownKeys, Algorithm string
	localKey                                           ssh.PublicKey // Only from the actual handshake and an exact OS known_hosts match.
	priorSerial                                        string        // From an exact previously verified installer trust record, if any.
}

func (c *printerKeyChange) Error() string {
	return fmt.Sprintf("SSH identity changed. Previous %s. Offered %s.", c.Previous, c.Presented)
}
func keyRecordPath(ip string) (string, error) {
	root, err := os.UserConfigDir()
	if err != nil {
		return "", err
	}
	return filepath.Join(root, "Snorca-Patch-Installer", "trusted-printers", fmt.Sprintf("%x.json", sha256.Sum256([]byte(ip)))), nil
}
func knownPrinterKeys(path, address string, remote net.Addr, key ssh.PublicKey) (bool, string, error) {
	if _, err := os.Stat(path); errors.Is(err, os.ErrNotExist) {
		return false, "", nil
	} else if err != nil {
		return false, "", err
	}
	cb, err := knownhosts.New(path)
	if err != nil {
		return false, "", err
	}
	err = cb(address, remote, key)
	if err == nil {
		return true, ssh.FingerprintSHA256(key), nil
	}
	var mismatch *knownhosts.KeyError
	if !errors.As(err, &mismatch) {
		return false, "", err
	} // includes revoked keys
	var fps []string
	for _, v := range mismatch.Want {
		fps = append(fps, ssh.FingerprintSHA256(v.Key))
	}
	sort.Strings(fps)
	return false, strings.Join(fps, ", "), nil
}

// Prefer a supported algorithm already recorded by the user's SSH client for
// this exact address. Preference is not trust: the original host-key callback
// still validates the actual offered key and any existing installer pin.
func preferredPrinterKeyAlgorithms(ip string) []string {
	home, err := os.UserHomeDir()
	if err != nil {
		return nil
	}
	addr := net.JoinHostPort(ip, "22")
	remote := &net.TCPAddr{IP: net.ParseIP(ip), Port: 22}
	cb, err := knownhosts.New(filepath.Join(home, ".ssh", "known_hosts"))
	if err != nil {
		return nil
	}
	// A deliberately non-authenticating placeholder only reads knownhosts'
	// exact-address candidate key list. It is never sent to a printer.
	placeholder, err := ssh.NewPublicKey(ed25519.PublicKey(make([]byte, ed25519.PublicKeySize)))
	if err != nil {
		return nil
	}
	var mismatch *knownhosts.KeyError
	if !errors.As(cb(addr, remote, placeholder), &mismatch) {
		return nil
	}
	var pin printerKeyRecord
	if p, e := keyRecordPath(ip); e == nil {
		if data, e := os.ReadFile(p); e == nil {
			_ = json.Unmarshal(data, &pin)
		}
	}
	preferred := ""
	for _, k := range mismatch.Want {
		kind := k.Key.Type()
		if kind != ssh.KeyAlgoED25519 && kind != ssh.KeyAlgoECDSA256 {
			continue
		}
		if pin.Address == ip && pin.Fingerprint == ssh.FingerprintSHA256(k.Key) {
			preferred = kind
			break
		}
		if preferred == "" || kind == ssh.KeyAlgoED25519 {
			preferred = kind
		}
	}
	if preferred == "" {
		return nil
	}
	result := []string{preferred}
	for _, algo := range ssh.SupportedAlgorithms().HostKeys {
		if algo != preferred {
			result = append(result, algo)
		}
	}
	return result
}
func (p *printer) checkSavedKey(ip, address string, remote net.Addr, key ssh.PublicKey) (bool, error) {
	home, err := os.UserHomeDir()
	if err != nil {
		return false, err
	}
	known, baseline, err := knownPrinterKeys(filepath.Join(home, ".ssh", "known_hosts"), address, remote, key)
	if err != nil {
		return false, err
	}
	p.baselines[ip] = baseline
	recordPath, err := keyRecordPath(ip)
	if err != nil {
		return false, err
	}
	data, err := os.ReadFile(recordPath)
	fingerprint := ssh.FingerprintSHA256(key)
	prev := baseline
	priorSerial := ""
	if err == nil {
		var record printerKeyRecord
		if json.Unmarshal(data, &record) != nil || record.Serial == "" || record.Address != ip || record.Fingerprint == "" {
			return false, errors.New("Unreadable printer trust record")
		}
		if record.Fingerprint == fingerprint && (known || record.KnownKeys == baseline) {
			return true, nil
		}
		prev = record.Fingerprint
		priorSerial = record.Serial
	} else if !errors.Is(err, os.ErrNotExist) {
		return false, err
	} else if session := p.accepted[ip]; session != "" {
		if session == fingerprint && (baseline == "" || known) {
			return true, nil
		}
		prev = session
	} else if known {
		return true, nil
	}
	if prev == "" {
		return false, nil
	}
	change := &printerKeyChange{Address: ip, Previous: prev, Presented: fingerprint, KnownKeys: baseline, Algorithm: key.Type(), priorSerial: priorSerial}
	if known && change.canReview() {
		change.localKey = key
	}
	return false, change
}
func (c printerKeyChange) canReview() bool {
	return c.Algorithm == ssh.KeyAlgoED25519 || c.Algorithm == ssh.KeyAlgoECDSA256
}

// Re-read the computer's independently saved key both on confirmation and
// immediately before writing the installer pin. Never treat merely observing
// a new network key as authorization.
func (change printerKeyChange) computerTrustCurrent() bool {
	if !change.canReview() || change.localKey == nil || change.localKey.Type() != change.Algorithm ||
		ssh.FingerprintSHA256(change.localKey) != change.Presented {
		return false
	}
	home, err := os.UserHomeDir()
	if err != nil {
		return false
	}
	address := net.JoinHostPort(change.Address, "22")
	remote := &net.TCPAddr{IP: net.ParseIP(change.Address), Port: 22}
	ok, baseline, err := knownPrinterKeys(filepath.Join(home, ".ssh", "known_hosts"), address, remote, change.localKey)
	return err == nil && ok && baseline == change.KnownKeys
}
func (change printerKeyChange) verificationProblem(reportedSerial, physicalSerial, trustedFingerprint string) string {
	if !change.canReview() {
		return "This printer connection cannot be verified."
	}
	if reportedSerial == "" || reportedSerial != strings.TrimSpace(physicalSerial) {
		return "The serial number does not match the printer label."
	}
	if strings.TrimSpace(trustedFingerprint) == "" && change.localKey != nil {
		if change.computerTrustCurrent() {
			return ""
		}
		return "Your computer's trusted printer entry changed. Go back and reconnect."
	}
	if change.Presented != strings.TrimSpace(trustedFingerprint) {
		return "The fingerprint does not match this connection. Choose How to verify."
	}
	return ""
}
func (change printerKeyChange) matchesVerification(reportedSerial, physicalSerial, trustedFingerprint string) bool {
	return change.verificationProblem(reportedSerial, physicalSerial, trustedFingerprint) == ""
}

func enrollPrinterKey(change printerKeyChange, reportedSerial, physicalSerial, trustedFingerprint string) error {
	if problem := change.verificationProblem(reportedSerial, physicalSerial, trustedFingerprint); problem != "" {
		return errors.New(problem)
	}
	path, err := keyRecordPath(change.Address)
	if err != nil {
		return err
	}
	dir := filepath.Dir(path)
	if err = os.MkdirAll(dir, 0700); err != nil {
		return err
	}
	tmp, err := os.CreateTemp(dir, ".enroll-")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	err = json.NewEncoder(tmp).Encode(printerKeyRecord{change.Address, reportedSerial, change.Presented, change.KnownKeys, change.Previous})
	if err == nil {
		err = tmp.Sync()
	}
	cerr := tmp.Close()
	if err != nil {
		return err
	}
	if cerr != nil {
		return cerr
	}
	return os.Rename(tmp.Name(), path)
}

func verifiedFirmwareRotation(ip string, before, after firmwareSnapshot) bool {
	if !after.target() || before.Serial == "" || before.Serial != after.Serial || before.HostKey == "" || before.HostKey == after.HostKey || before.BootID == after.BootID || before.Slot == after.Slot {
		return false
	}
	path, err := keyRecordPath(ip)
	if err != nil {
		return false
	}
	data, err := os.ReadFile(path)
	if err != nil {
		return false
	}
	var rec printerKeyRecord
	if json.Unmarshal(data, &rec) != nil || rec.Address != ip || rec.Serial != after.Serial || rec.Fingerprint != after.HostKey {
		return false
	}
	for _, fp := range strings.Split(rec.Previous, ", ") {
		if fp == before.HostKey {
			return true
		}
	}
	return false
}

func (p *printer) pinFirmwareSource(ip string, s firmwareSnapshot) error {
	if s.Serial == "" || s.HostKey == "" || s.HostKey != p.accepted[ip] {
		return errors.New("Firmware source SSH identity is unverified")
	}
	path, err := keyRecordPath(ip)
	if err != nil {
		return err
	}
	data, err := os.ReadFile(path)
	if err == nil {
		var record printerKeyRecord
		if json.Unmarshal(data, &record) != nil || record.Serial != s.Serial || record.Fingerprint != s.HostKey || record.Address != ip {
			return errors.New("Existing printer pin differs from the verified firmware source")
		}
		return nil
	}
	if !errors.Is(err, os.ErrNotExist) {
		return err
	}
	if err = os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	data, err = json.Marshal(printerKeyRecord{Address: ip, Serial: s.Serial, Fingerprint: s.HostKey, KnownKeys: p.baselines[ip]})
	if err != nil {
		return err
	}
	return writeRecoveryRecord(filepath.Dir(path), filepath.Base(path), data)
}
