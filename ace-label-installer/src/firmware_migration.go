package main

import (
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"
)

//go:embed payload/managed19_restore.py
var managedRestoreCode string

//go:embed payload/firmware-migration.py
var migrationBody string

var migrationCode = firmwareSlotCode + "\n" + migrationBody

//go:embed payload/managed19_restore.json
var managedRestoreProfile json.RawMessage

const migrationOrigin = "2.2.0-paxx12-develop-750ff7f"
const migrationRequirement = "Requires PAXX 2.2.0 build 750ff7f (extended-multiace) with managed MultiACE 2.00."

func validMigrationSnapshot(s firmwareSnapshot) error {
	if s.Serial == "" || s.BootID == "" || (s.Slot != "A" && s.Slot != "B") ||
		s.Build != migrationOrigin || s.Profile != "extended-multiace" ||
		(s.Managed && strings.SplitN(s.MultiACE, "+", 2)[0] != "2.00") {
		return errors.New(migrationRequirement)
	}
	return nil
}

func (a *app) migrationAction(s firmwareSnapshot, action string) (string, error) {
	if err := validMigrationSnapshot(s); err != nil {
		return "", err
	}
	if action != "inspect" && action != "restore" && action != "disable" {
		return "", errors.New("Invalid migration operation")
	}
	request, err := json.Marshal(struct {
		Action   string
		Snapshot firmwareSnapshot
		Bundle   json.RawMessage
	}{action, s, managedRestoreProfile})
	if err != nil {
		return "", err
	}
	script := managedRestoreCode + "\n" + migrationCode
	cmd := fmt.Sprintf("/usr/bin/python3 -I -B -c 'import sys; exec(compile(sys.stdin.buffer.read(%d), \"<snorca-managed-restore>\", \"exec\"))'", len(script))
	data := append([]byte(script), request...)
	out, code, runErr := a.p.run(cmd, data, 4*time.Minute)
	if action == "restore" && strings.TrimSpace(out) == "snorca-reboot-requested" {
		return "reboot", nil // only dispatch. A changed boot ID and the restore journal must prove completion.
	}
	var result struct{ State, Error string }
	if json.Unmarshal([]byte(out), &result) == nil && result.Error != "" {
		return "", errors.New(result.Error)
	}
	if runErr != nil || code != 0 || result.State == "" {
		return "", fmt.Errorf("The migration operation did not return a complete response (exit %d). Reconnect to check the printer before continuing", code)
	}
	return result.State, nil
}

func (a *app) firmwareMigrationPlan(s firmwareSnapshot) (string, error) {
	state, err := a.migrationAction(s, "inspect")
	if err != nil {
		return "", err
	}
	switch state {
	case "restore", "resume-restore", "restore-reboot":
		return "Restore the 11 Snorca-managed files, restart and verify them, then disable managed MultiACE and verify the second restart.", nil
	case "disable":
		return "Verified original files. Disable managed MultiACE through Firmware Config, restart and verify removal before uploading firmware.", nil
	case "disabled":
		return "Managed MultiACE is disabled. Resume using this printer’s verified recovery folder.", nil
	default:
		return "", errors.New("Unexpected migration state")
	}
}

func pinMigrationSnapshot(dir, name string, s firmwareSnapshot) (firmwareSnapshot, error) {
	var original firmwareSnapshot
	path := filepath.Join(dir, name)
	info, err := os.Lstat(path)
	if os.IsNotExist(err) {
		raw, e := json.Marshal(s)
		if e != nil {
			return original, e
		}
		f, e := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
		if e != nil {
			return original, e
		}
		if _, e = f.Write(raw); e == nil {
			e = f.Sync()
		}
		if closeErr := f.Close(); e == nil {
			e = closeErr
		}
		return s, e
	}
	if err != nil {
		return original, err
	}
	if !info.Mode().IsRegular() || info.Size() > 8192 {
		return original, errors.New("Unexpected migration receipt")
	}
	raw, err := os.ReadFile(path)
	if err != nil {
		return original, err
	}
	if err = json.Unmarshal(raw, &original); err != nil {
		return original, err
	}
	if original.Serial != s.Serial || original.Build != s.Build || original.Profile != s.Profile || original.Slot != s.Slot || !original.Managed || validMigrationSnapshot(original) != nil {
		return original, errors.New("The recovery receipt belongs to a different printer, build, or firmware slot")
	}
	return original, nil
}

func (a *app) prepareFirmwareSource(s firmwareSnapshot, recoveryDir string, onMutation func(), restoreOnly bool) (bool, error) {
	if err := validMigrationSnapshot(s); err != nil {
		return false, err
	}
	// The first invocation requires an active managed source. The verified
	// recovery snapshot survives both restarts and binds the workflow to one printer.
	if !s.Managed {
		for _, n := range []string{"MIGRATION-SOURCE.json", "MIGRATION-DISABLE.json"} {
			if _, err := os.Lstat(filepath.Join(recoveryDir, n)); err != nil {
				return false, errors.New("Resume with the recovery folder created before managed MultiACE was disabled")
			}
		}
	}
	if _, err := os.Lstat(filepath.Join(recoveryDir, "MIGRATION-SOURCE.json")); os.IsNotExist(err) {
		if err := verifyFirmwareRecovery(recoveryDir, s); err != nil {
			return false, err
		}
	}
	origin, err := pinMigrationSnapshot(recoveryDir, "MIGRATION-SOURCE.json", s)
	if err != nil {
		return false, err
	}
	if err := verifyFirmwareRecovery(recoveryDir, origin); err != nil {
		return false, err
	}
	state, err := a.migrationAction(s, "inspect")
	if err != nil {
		return false, err
	}
	if restoreOnly != (state == "restore") {
		return false, errors.New("Managed restore state changed; recheck before preparing the printer")
	}
	switch state {
	case "restore":
		onMutation()
		state, err = a.guardedManagedRestore(s)
	case "resume-restore", "restore-reboot":
		onMutation()
		state, err = a.migrationAction(s, "restore")
	case "disable":
		_, err = pinMigrationSnapshot(recoveryDir, "MIGRATION-DISABLE.json", s)
		if err == nil {
			onMutation()
			state, err = a.migrationAction(s, "disable")
		}
	case "disabled":
		before, err := pinMigrationSnapshot(recoveryDir, "MIGRATION-DISABLE.json", s)
		if err != nil {
			return false, err
		}
		if before.BootID == s.BootID {
			return false, errors.New("Wait for PAXX to restart after disabling managed MultiACE")
		}
		return false, nil
	default:
		return false, errors.New("Unrecognized migration state")
	}
	if err != nil {
		return false, err
	}
	if state != "reboot" {
		return false, errors.New("The source operation has not acknowledged a restart")
	}
	return true, nil
}
