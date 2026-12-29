package main

import (
	"archive/tar"
	"compress/gzip"
	"crypto/rand"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path"
	"path/filepath"
	"reflect"
	"regexp"
	"strings"
	"time"
)

//go:embed recovery/files.py
var recoveryProgram []byte

const recoveryArchive = "printer-files.tar.gz"
const recoveryManifest = "RECOVERY.json"
const maxRecoverySize = 2 << 30

var recoveryID = regexp.MustCompile(`^[a-zA-Z0-9_-]{1,96}$`)

type recoveryEntry struct {
	Path     string
	Type     byte
	Size     int64
	Mode     int64
	UID, GID int
	Link     string `json:",omitempty"`
	SHA256   string `json:",omitempty"`
}
type recoveryReceipt struct {
	Version int
	Before  firmwareSnapshot
	SHA256  string
	Files   []recoveryEntry
}

func writeRecoveryRecord(dir, name string, data []byte) error {
	dest := filepath.Join(dir, name)
	if existing, err := readRecoveryFile(dest); err == nil {
		if string(existing) == string(data) {
			return nil
		}
		return errors.New("a different recovery record already exists")
	} else if !os.IsNotExist(err) {
		return err
	}
	return createRecoveryRecord(dir, name, data)
}

// Publish a fully flushed record without replacing any existing reservation.
func createRecoveryRecord(dir, name string, data []byte) error {
	dest := filepath.Join(dir, name)
	f, err := os.CreateTemp(dir, ".record-")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(data); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Link(f.Name(), dest); err != nil {
		return err
	}
	return syncRecoveryDirectory(dir)
}
func readRecoveryFile(p string) ([]byte, error) {
	st, err := os.Lstat(p)
	if err != nil {
		return nil, err
	}
	if !st.Mode().IsRegular() || st.Size() > 100<<20 {
		return nil, errors.New("unsafe recovery record")
	}
	return os.ReadFile(p)
}
func inspectRecoveryArchive(filename string) (string, []recoveryEntry, error) {
	var entries []recoveryEntry
	st, err := os.Lstat(filename)
	if err != nil {
		return "", nil, err
	}
	if !st.Mode().IsRegular() || st.Size() > maxRecoverySize {
		return "", nil, errors.New("invalid recovery archive")
	}
	f, err := os.Open(filename)
	if err != nil {
		return "", nil, err
	}
	defer f.Close()
	h := sha256.New()
	z, err := gzip.NewReader(io.TeeReader(f, h))
	if err != nil {
		return "", nil, err
	}
	defer z.Close()
	in := tar.NewReader(z)
	seen := map[string]bool{}
	var total int64
	for {
		item, e := in.Next()
		if e == io.EOF {
			break
		}
		if e != nil {
			return "", nil, e
		}
		name := strings.TrimSuffix(item.Name, "/")
		if path.IsAbs(name) || name != path.Clean(name) || strings.HasPrefix(name, "../") || strings.Contains(name, "\\") || seen[name] {
			return "", nil, errors.New("invalid recovery entry")
		}
		allowed := false
		for _, root := range []string{"oem/printer_data/config", "oem/apps/multiace", "oem/.snorca-patch-backups"} {
			if name == root || strings.HasPrefix(name, root+"/") {
				allowed = true
				break
			}
		}
		if !allowed && name != "oem/.printer_data" && name != "oem/.debug" {
			return "", nil, errors.New("unexpected recovery path")
		}
		seen[name] = true
		row := recoveryEntry{Path: name, Type: item.Typeflag, Size: item.Size, Mode: item.Mode, UID: item.Uid, GID: item.Gid, Link: item.Linkname}
		total += item.Size
		if item.Size < 0 || total > maxRecoverySize || len(entries) >= 200000 {
			return "", nil, errors.New("recovery size limit exceeded")
		}
		switch item.Typeflag {
		case tar.TypeReg, tar.TypeRegA:
			fh := sha256.New()
			if n, e := io.Copy(fh, in); e != nil || n != item.Size {
				return "", nil, errors.New("incomplete recovery entry")
			}
			row.SHA256 = hex.EncodeToString(fh.Sum(nil))
		case tar.TypeDir, tar.TypeSymlink:
		default:
			return "", nil, errors.New("unsupported recovery entry type")
		}
		entries = append(entries, row)
	}
	if _, err = io.Copy(io.Discard, z); err != nil {
		return "", nil, err
	}
	for _, req := range []string{"oem/printer_data/config/extended/extended2.cfg", "oem/printer_data/config/extended/ace.cfg"} {
		if !seen[req] {
			return "", nil, fmt.Errorf("missing required recovery entry %s", req)
		}
	}
	return hex.EncodeToString(h.Sum(nil)), entries, nil
}
func verifyFirmwareRecovery(dir string, s firmwareSnapshot) error {
	if err := verifyRecoveryPrivacy(dir); err != nil {
		return err
	}
	raw, err := readRecoveryFile(filepath.Join(dir, recoveryManifest))
	if err != nil {
		return err
	}
	var rec recoveryReceipt
	if err = json.Unmarshal(raw, &rec); err != nil {
		return err
	}
	if rec.Version != 1 || !reflect.DeepEqual(rec.Before, s) {
		return errors.New("recovery record belongs to another printer state")
	}
	digest, entries, err := inspectRecoveryArchive(filepath.Join(dir, recoveryArchive))
	if err != nil {
		return err
	}
	if s.Managed {
		found := false
		for _, e := range entries {
			if e.Path == "oem/apps/multiace/latest" && e.Type == tar.TypeSymlink {
				found = true
				break
			}
		}
		if !found {
			return errors.New("missing managed provider link in recovery archive")
		}
	}
	if digest != rec.SHA256 || !reflect.DeepEqual(entries, rec.Files) {
		return errors.New("recovery archive failed read-back verification")
	}
	return nil
}
func recoveryBase(root, serial string, create bool) (string, error) {
	if !recoveryID.MatchString(serial) {
		return "", errors.New("invalid printer serial")
	}
	if err := checkRecoveryVolume(root); err != nil {
		return "", err
	}
	base := root
	for _, part := range []string{"Snorca U1 " + serial} {
		base = filepath.Join(base, part)
		if create {
			if err := os.Mkdir(base, 0700); err != nil && !os.IsExist(err) {
				return "", err
			}
		}
		st, err := os.Lstat(base)
		if err != nil {
			return "", err
		}
		if !st.IsDir() || st.Mode()&os.ModeSymlink != 0 {
			return "", errors.New("recovery folders must be real directories")
		}
	}
	return base, nil
}
func lookupFirmwareRecovery(root, ip string, s firmwareSnapshot) (before firmwareSnapshot, dir string, attempt bool, err error) {
	base, err := recoveryBase(root, s.Serial, false)
	if os.IsNotExist(err) {
		return before, "", false, nil
	}
	if err != nil {
		return
	}
	dirs, err := os.ReadDir(base)
	if err != nil {
		return
	}
	for _, d := range dirs {
		if !strings.HasPrefix(d.Name(), "upgrade-") {
			continue
		}
		candidate := filepath.Join(base, d.Name())
		if e := verifyRecoveryPrivacy(candidate); e != nil {
			return before, "", false, e
		}
		if done, e := readRecoveryFile(filepath.Join(candidate, "cleanup-complete.json")); e == nil && string(done) == `{"completed":true}` {
			continue
		} else if e != nil && !os.IsNotExist(e) {
			return before, "", false, e
		}
		if dir != "" {
			return before, "", false, errors.New("multiple unfinished firmware upgrades exist for this printer")
		}
		raw, e := readRecoveryFile(filepath.Join(candidate, recoveryManifest))
		if e != nil {
			return before, "", false, e
		}
		var rec recoveryReceipt
		if e = json.Unmarshal(raw, &rec); e != nil {
			return before, "", false, e
		}
		if rec.Before.Serial != s.Serial || s.HostKey == "" {
			return before, "", false, errors.New("recovery serial differs")
		}
		if e = verifyFirmwareRecovery(candidate, rec.Before); e != nil {
			return before, "", false, e
		}
		pre, e := firmwareUploadSnapshot(candidate, rec.Before)
		if e != nil && !os.IsNotExist(e) {
			return before, "", false, e
		}
		attempt = e == nil
		if rec.Before.HostKey != s.HostKey && (!attempt || !recoveryTargetIdentity(rec.Before, pre, s) || !verifiedFirmwareRotation(ip, rec.Before, s)) {
			return before, "", false, errors.New("recovery record is pinned to another SSH host key")
		}
		before, dir = rec.Before, candidate
	}
	return
}
func (a *app) saveFirmwareRecovery(s firmwareSnapshot) (string, error) {
	if !recoveryID.MatchString(s.BootID) || s.HostKey == "" {
		return "", errors.New("invalid managed printer recovery identity")
	}
	root := a.firmwareRecoveryRoot
	base, err := recoveryBase(root, s.Serial, true)
	if err != nil {
		return "", err
	}
	previous, path, _, err := lookupFirmwareRecovery(root, a.ip, s)
	if err != nil {
		return "", err
	}
	if path != "" {
		if !reflect.DeepEqual(previous, s) {
			return "", errors.New("resume the previous firmware upgrade from its recovery record")
		}
		return path, nil
	}
	dir, err := os.MkdirTemp(base, ".pending-"+time.Now().UTC().Format("20060102T150405Z")+"-")
	if err != nil {
		return "", err
	}
	defer os.RemoveAll(dir) // Only our private staging directory; renamed on success.
	if err = makeRecoveryPrivate(dir); err != nil {
		return "", err
	}
	if err = verifyRecoveryPrivacy(dir); err != nil {
		return "", err
	}
	file, err := os.OpenFile(filepath.Join(dir, recoveryArchive), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return "", err
	}
	a.p.mu.Lock()
	client := a.p.client
	a.p.mu.Unlock()
	if client == nil {
		file.Close()
		return "", errNotConnected
	}
	session, err := client.NewSession()
	if err != nil {
		file.Close()
		return "", err
	}
	defer session.Close()
	stdout, err := session.StdoutPipe()
	if err != nil {
		file.Close()
		return "", err
	}
	session.Stdin = strings.NewReader(string(recoveryProgram))
	session.Stderr = io.Discard
	layout := "standalone"
	if s.Managed {
		layout = "managed"
	}
	if err = session.Start("python3 -I -B - archive " + layout); err != nil {
		file.Close()
		return "", err
	}
	timer := time.AfterFunc(15*time.Minute, func() { _ = session.Close() })
	defer timer.Stop()
	n, err := io.Copy(file, io.LimitReader(stdout, maxRecoverySize+1))
	if err == nil && n > maxRecoverySize {
		err = errors.New("recovery archive exceeds size limit")
	}
	if err != nil {
		session.Close()
	} else if e := session.Wait(); e != nil {
		err = errors.New("printer recovery capture failed; check the prior upload and source configuration")
	}
	if err == nil {
		err = file.Sync()
	}
	if e := file.Close(); err == nil {
		err = e
	}
	if err != nil {
		return "", err
	}
	digest, entries, err := inspectRecoveryArchive(filepath.Join(dir, recoveryArchive))
	if err != nil {
		return "", err
	}
	rec, err := json.MarshalIndent(recoveryReceipt{Version: 1, Before: s, SHA256: digest, Files: entries}, "", "  ")
	if err != nil {
		return "", err
	}
	if err = writeRecoveryRecord(dir, recoveryManifest, rec); err != nil {
		return "", err
	}
	if err = verifyFirmwareRecovery(dir, s); err != nil {
		return "", err
	}
	// Boot-specific final path prevents duplicate completed snapshots from concurrent captures.
	final := filepath.Join(base, "upgrade-"+s.BootID)
	if err = os.Rename(dir, final); err != nil {
		return "", err
	}
	if err = syncRecoveryDirectory(base); err != nil {
		return "", err
	}
	return final, nil
}

type firmwareUploadIntent struct {
	Before, Preflash firmwareSnapshot
	AttemptID        string
}

func validPreflash(before, pre firmwareSnapshot) bool {
	return before.Serial != "" && before.Serial == pre.Serial && before.HostKey != "" && before.HostKey == pre.HostKey && before.Build == pre.Build && before.Profile == pre.Profile && before.Slot == pre.Slot && (pre.Slot == "A" || pre.Slot == "B") && !pre.Managed && recoveryID.MatchString(pre.BootID)
}
func dispatchProof(pre firmwareSnapshot, attemptID string) string {
	fields := []string{"snorca-firmware-dispatch-v1", firmwareBIN, attemptID, pre.Serial, pre.BootID, pre.Slot}
	return fmt.Sprintf("%x", sha256.Sum256([]byte(strings.Join(fields, "\x00"))))
}

var attemptToken = regexp.MustCompile(`^[a-f0-9]{32}$`)

func readUploadIntent(dir string, before firmwareSnapshot) (firmwareUploadIntent, error) {
	var record firmwareUploadIntent
	body, e := readRecoveryFile(filepath.Join(dir, "upload-intent.json"))
	if e != nil {
		return firmwareUploadIntent{}, e
	}
	if e = json.Unmarshal(body, &record); e != nil {
		return firmwareUploadIntent{}, e
	}
	if !attemptToken.MatchString(record.AttemptID) || !reflect.DeepEqual(record.Before, before) || !validPreflash(before, record.Preflash) {
		return firmwareUploadIntent{}, errors.New("upload record differs from verified source")
	}
	return record, nil
}

func firmwareUploadSnapshot(dir string, before firmwareSnapshot) (firmwareSnapshot, error) {
	rec, err := readUploadIntent(dir, before)
	return rec.Preflash, err
}

// Only the caller that creates this reservation may send an upload. Its token
// also prevents a delayed rejection from clearing another process's later retry.
func markFirmwareUploadAttempt(dir string, before, pre firmwareSnapshot) (string, error) {
	if err := verifyFirmwareRecovery(dir, before); err != nil {
		return "", err
	}
	if !validPreflash(before, pre) {
		return "", errors.New("the prepared printer identity changed before upload")
	}
	var nonce [16]byte
	if _, err := rand.Read(nonce[:]); err != nil {
		return "", err
	}
	id := hex.EncodeToString(nonce[:])
	body, err := json.Marshal(firmwareUploadIntent{Before: before, Preflash: pre, AttemptID: id})
	if err != nil {
		return "", err
	}
	err = withFirmwareRecordLock(dir, func() error { return createRecoveryRecord(dir, "upload-intent.json", body) })
	if err != nil {
		return "", err
	}
	return id, nil
}

// The transport caller must have positively verified a pre-dispatch rejection.
func archiveRejectedFirmwareAttempt(dir string, before, pre firmwareSnapshot, id string) error {
	if err := verifyFirmwareRecovery(dir, before); err != nil {
		return err
	}
	decoded, err := hex.DecodeString(id)
	if err != nil || len(decoded) != 16 || hex.EncodeToString(decoded) != id || !validPreflash(before, pre) {
		return errors.New("invalid firmware reservation identity")
	}
	expected, err := json.Marshal(firmwareUploadIntent{Before: before, Preflash: pre, AttemptID: id})
	if err != nil {
		return err
	}
	return withFirmwareRecordLock(dir, func() error {
		from := filepath.Join(dir, "upload-intent.json")
		to := filepath.Join(dir, "upload-rejected-"+id+".json")
		archived, e := readRecoveryFile(to)
		if e == nil {
			if string(archived) == string(expected) {
				return nil
			}
			return errors.New("conflicting rejection record")
		}
		if !os.IsNotExist(e) {
			return e
		}
		current, e := readRecoveryFile(from)
		if e != nil {
			return e
		}
		if string(current) != string(expected) {
			return errors.New("this upload reservation belongs to another attempt")
		}
		if e = os.Rename(from, to); e != nil {
			return e
		}
		return syncRecoveryDirectory(dir)
	})
}
func recoveryTargetIdentity(before, pre, after firmwareSnapshot) bool {
	return before.Serial != "" && before.Serial == after.Serial && before.HostKey != "" && after.HostKey != "" && recoveryID.MatchString(after.BootID) && pre.BootID != after.BootID && before.BootID != after.BootID && pre.Slot != after.Slot && (after.Slot == "A" || after.Slot == "B") && after.target()
}
func (a *app) cleanFirmwareResidue(before, after firmwareSnapshot, dir string) error {
	if err := verifyFirmwareRecovery(dir, before); err != nil {
		return err
	}
	intent, err := readUploadIntent(dir, before)
	if err != nil {
		return err
	}
	pre := intent.Preflash
	if !recoveryTargetIdentity(before, pre, after) || (before.HostKey != after.HostKey && !verifiedFirmwareRotation(a.ip, before, after)) {
		return errors.New("cleanup requires the verified target key, firmware, boot and slot")
	}
	program := append([]byte("__name__='snorca_status'\n"), firmwareProbe...)
	program = append(program, firmwareStage...)
	program = append(program, []byte("\n__name__='__main__'\n")...)
	program = append(program, recoveryProgram...)
	proof := dispatchProof(pre, intent.AttemptID)
	args := fmt.Sprintf(" %s %s %s %x %s", after.BootID, after.Slot, proof, sha256.Sum256([]byte(after.Serial)), pre.Slot)
	const reserved = "cleanup-started.json"
	receipt, err := json.Marshal(struct {
		Target        firmwareSnapshot
		DispatchProof string
	}{after, proof})
	if err != nil {
		return err
	}
	existing, err := readRecoveryFile(filepath.Join(dir, reserved))
	if os.IsNotExist(err) {
		// Verify the device dispatch marker before allowing a retry with both files already removed.
		out, code, e := a.p.run("python3 -I -B - plan-clean"+args, program, 3*time.Minute)
		if e != nil {
			return e
		}
		if code != 0 || strings.TrimSpace(out) != "Ready" {
			return errors.New("could not verify the firmware upload marker and staging file for cleanup")
		}
		if e = writeRecoveryRecord(dir, reserved, receipt); e != nil {
			return e
		}
	} else if err != nil {
		return err
	} else if string(existing) != string(receipt) {
		return errors.New("prior cleanup record belongs to another target boot")
	}
	out, code, err := a.p.run("python3 -I -B - clean"+args, program, 3*time.Minute)
	if err != nil {
		return err
	}
	if code != 0 {
		return errors.New("could not verify the completed firmware upload")
	}
	result := strings.TrimSpace(out)
	if result != "Already clean" && result != "Removed verified completed firmware upload" && !strings.HasPrefix(result, "Preserved staging file: ") {
		return errors.New("unexpected cleanup result")
	}
	a.p.logf("%s", result)
	if strings.HasPrefix(result, "Preserved") {
		return errors.New(result)
	}
	return writeRecoveryRecord(dir, "cleanup-complete.json", []byte(`{"completed":true}`))
}
