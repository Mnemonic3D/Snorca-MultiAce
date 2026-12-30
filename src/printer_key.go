package main

import (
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
type printerKeyChange struct{ Address, Previous, Presented, KnownKeys, Algorithm string }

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
	if err == nil {
		var record printerKeyRecord
		if json.Unmarshal(data, &record) != nil || record.Serial == "" || record.Address != ip || record.Fingerprint == "" {
			return false, errors.New("Unreadable printer trust record")
		}
		if record.Fingerprint == fingerprint && (known || record.KnownKeys == baseline) {
			return true, nil
		}
		prev = record.Fingerprint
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
	return false, &printerKeyChange{ip, prev, fingerprint, baseline, key.Type()}
}
func (c printerKeyChange) canReview() bool {
	return c.Algorithm == ssh.KeyAlgoED25519 || c.Algorithm == ssh.KeyAlgoECDSA256
}

func (change printerKeyChange) matchesVerification(reportedSerial, physicalSerial, trustedFingerprint string) bool {
	return change.canReview() && reportedSerial != "" && reportedSerial == strings.TrimSpace(physicalSerial) && change.Presented == strings.TrimSpace(trustedFingerprint)
}

func enrollPrinterKey(change printerKeyChange, reportedSerial, physicalSerial, trustedFingerprint string) error {
	if !change.matchesVerification(reportedSerial, physicalSerial, trustedFingerprint) {
		return errors.New("Printer serial or independently verified SSH fingerprint did not match")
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
