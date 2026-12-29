package main

import (
	"context"
	"errors"
	"fmt"
	"net/http"
	"time"
)

func supportedFirmwareSource(s firmwareSnapshot) bool {
	if s.Profile == "extended-multiace" && s.Build == migrationOrigin {
		return (s.Managed && s.MultiACE == "2.00+fc2142e0") || (!s.Managed && s.MultiACE == "")
	}
	return !s.Managed && s.Profile == "extended-decay71" && (s.Build == "2.1.2-paxx12-25" || s.Build == "rolling-9ebad4a") && (s.MultiACE == "2.00+cb9d1305" || s.MultiACE == "1.99+50a9d549" || s.MultiACE == "1.99.1+931800f6")
}
func (a *app) restoreList() ([]string, bool, error) {
	report, err := a.unifiedRun("firmware-inventory", nil)
	if err != nil {
		return nil, false, err
	}
	if !report.Idle {
		return nil, false, errors.New("Wait for an idle printer.")
	}
	var pending []string
	for _, spec := range patchSpecs {
		f := report.Features[spec.id]
		switch f.State {
		case "available", "pending-restore", "locked-stock":
		case "installed", "pending-install", "repair", "upgrade":
			pending = append(pending, spec.id)
		default:
			return nil, false, fmt.Errorf("Cannot verify %s. %s", spec.name, f.Detail)
		}
	}
	return pending, report.Reboot, nil
}
func (a *app) firmwarePlan(s firmwareSnapshot) (string, error) {
	if !supportedFirmwareSource(s) {
		return "", fmt.Errorf("Guided upgrade unavailable for %s (%s), MultiACE %s.", s.Build, s.Profile, s.MultiACE)
	}
	if s.Profile == "extended-multiace" {
		return a.firmwareMigrationPlan(s)
	}
	old, _, err := a.restoreList()
	if err != nil {
		return "", err
	}
	if len(old) > 0 {
		return "The installer will restore the existing Snorca patches before upgrading.", nil
	}
	return "The current installation is ready for the firmware upgrade.", nil
}
func (a *app) prepareStandaloneFirmware(onMutation func()) (bool, error) {
	keys, reboot, err := a.restoreList()
	if err != nil {
		return false, err
	}
	if len(keys) > 0 {
		onMutation()
		report, err := a.unifiedApply(true, keys)
		if err != nil {
			return false, err
		}
		reboot = report.Reboot
	}
	if reboot {
		onMutation()
		return true, a.unifiedReboot()
	}
	remaining, reboot, err := a.restoreList()
	if err == nil && (len(remaining) > 0 || reboot) {
		err = errors.New("Previous patch restore has not been verified.")
	}
	return false, err
}
func (a *app) reconnectFirmware(source firmwareSnapshot, pw string, timeout time.Duration) (firmwareSnapshot, error) {
	end := time.Now().Add(timeout)
	for time.Now().Before(end) {
		a.p.close()
		if err := a.p.connect(a.ip, pw, func(string, string, string) bool { return false }, true); err != nil {
			var ce *connError
			if errors.As(err, &ce) && (ce.kind == "key" || ce.kind == "auth") {
				return firmwareSnapshot{}, errors.New("Printer identity or credentials could not be verified after restart. Return to Sign in to review any replacement key." + httpFirmwareRecoveryHint(a.ip, source.Serial))
			}
			time.Sleep(3 * time.Second)
			continue
		}
		got, err := a.firmwareRead()
		if err == nil {
			if !source.samePrinter(got) {
				return got, errors.New("The connected printer serial changed.")
			}
			if got.BootID != source.BootID {
				return got, nil
			}
		}
		time.Sleep(3 * time.Second)
	}
	return firmwareSnapshot{}, errors.New("The printer has not confirmed a new, ready boot. Reopen Firmware upgrade to check status." + httpFirmwareRecoveryHint(a.ip, source.Serial))
}
func (a *app) verifyFirmwareTarget(s firmwareSnapshot) error {
	if !s.target() {
		return fmt.Errorf("Expected 1721d0f + MultiACE 2.01. The printer reports %s and %s.", s.Build, s.MultiACE)
	}
	report, err := a.unifiedRun("firmware-inventory", nil)
	if err != nil {
		return err
	}
	if report.Version != "2.01" || !report.Idle || report.Features["compat"].State == "unsupported" || report.Features["compat"].State == "" {
		return errors.New("The new firmware files or running MultiACE service could not be verified.")
	}
	return nil
}
func (a *app) firmwareWorkflow(path, pw string, status func(string)) error {
	status("Checking the connected printer…")
	before, err := a.firmwareRead()
	if err != nil {
		return err
	}
	initial, dir, attempt, err := lookupFirmwareRecovery(a.firmwareRecoveryRoot, a.ip, before)
	if err != nil {
		return err
	}
	if dir != "" && !before.samePrinter(initial) && !(attempt && verifiedFirmwareRotation(a.ip, initial, before)) {
		return errors.New("Recovery copy belongs to another printer.")
	}
	if before.target() {
		if err := a.verifyFirmwareTarget(before); err != nil {
			return err
		}
		if dir != "" && attempt {
			if !a.u.ask("The target firmware has been verified. Remove the completed upload and its matching dispatch marker?", "Clean up", "Keep files") {
				return errors.New("Firmware verified. Cleanup is pending.")
			}
			return a.cleanFirmwareResidue(initial, before, dir)
		}
		return nil
	}
	if attempt {
		return errors.New("An upload was already attempted. Keep the recovery copy and check the printer. The installer will not send a second upload.")
	}
	if dir != "" && (before.Build != initial.Build || before.Profile != initial.Profile) {
		return errors.New("Firmware no longer matches the saved migration.")
	}
	plan, err := a.firmwarePlan(before)
	if err != nil {
		return err
	}
	if _, code, err := a.p.run(firmwareSpaceCheck, nil, 10*time.Second); err != nil || code != 0 {
		return errors.New("The printer has an active update, an existing staged image, or insufficient space.")
	}
	var image *checkedImage
	if path == "" {
		status("Downloading and verifying the official 2.01 firmware bundle…")
		image, err = downloadFirmwareImage()
	} else {
		status("Verifying the selected firmware image…")
		image, err = prepareImage(path)
	}
	if err != nil {
		return err
	}
	defer image.discard()
	if err := a.checkFirmwareTransferGuard(before); err != nil {
		return err
	}
	c, err := a.firmwareClient()
	if err != nil {
		return err
	}
	ctx, cancel := context.WithTimeout(context.Background(), 8*time.Second)
	req, _ := http.NewRequestWithContext(ctx, "GET", "http://127.0.0.1/firmware-config/api/status", nil)
	resp, err := c.Do(req)
	if err != nil {
		cancel()
		return fmt.Errorf("Firmware Config is unavailable through this printer connection: %w", err)
	}
	resp.Body.Close()
	cancel()
	if resp.StatusCode != 200 {
		return fmt.Errorf("Firmware Config access requires attention (HTTP %d).", resp.StatusCode)
	}
	question := fmt.Sprintf("Upgrade printer %s from %s to PAXX 2.2.0 1721d0f + MultiACE 2.01?\n%s Keep it powered on and idle throughout the upgrade. The stock updater clears persistence settings.", before.Serial, before.Build, plan)
	if !a.u.ask(question, "Upgrade printer", "Cancel") {
		return errors.New("Upgrade canceled.")
	}
	if dir == "" {
		status("Saving and verifying the recovery copy…")
		dir, err = a.saveFirmwareRecovery(before)
		if err != nil {
			return err
		}
		initial = before
	}
	if err := a.p.pinFirmwareSource(a.ip, before); err != nil {
		return err
	}
	current := before
	for n := 0; n < 4; n++ {
		fresh, err := a.firmwareRead()
		if err != nil {
			return err
		}
		if !current.samePrinter(fresh) || fresh.Build != current.Build || fresh.Profile != current.Profile || fresh.BootID != current.BootID {
			return errors.New("Printer identity changed during preparation.")
		}
		status("Preparing the current installation…")
		entry, err := a.sourceGateEntry(fresh, "preparation_lease")
		if err != nil {
			return err
		}
		var reboot bool
		if entry == "preparation_restore" {
			// This adapter acquires and holds the device lock while it restores the managed provider.
			reboot, err = a.prepareFirmwareSource(fresh, dir, func() {}, true)
			if err != nil {
				return err
			}
		} else {
			lease, err := a.acquirePreparationLease(fresh, entry)
			if err != nil {
				return err
			}
			var mutationRequested bool
			onMutation := func() { mutationRequested = true }
			if fresh.Profile == "extended-multiace" {
				reboot, err = a.prepareFirmwareSource(fresh, dir, onMutation, false)
			} else {
				reboot, err = a.prepareStandaloneFirmware(onMutation)
			}
			if err != nil {
				if !mutationRequested {
					if releaseErr := lease.finish(false); releaseErr != nil {
						return fmt.Errorf("%v. %w", err, releaseErr)
					}
					return err
				}
				lease.close()
				return fmt.Errorf("%w. Preparation outcome requires verification before another attempt", err)
			}
			if err = lease.finish(reboot); err != nil {
				return err
			}
		}
		if !reboot {
			current = fresh
			break
		}
		status("Waiting for the printer to restart and verify the previous changes…")
		current, err = a.reconnectFirmware(fresh, pw, 8*time.Minute)
		if err != nil {
			return err
		}
		if current.Build != initial.Build || current.Profile != initial.Profile {
			return errors.New("Unexpected firmware after preparation reboot.")
		}
		if n == 3 {
			return errors.New("Preparation did not reach a verified state.")
		}
	}
	final, err := a.firmwareRead()
	if err != nil {
		return err
	}
	if !initial.samePrinter(final) || final.Build != initial.Build || final.Profile != initial.Profile || final.BootID != current.BootID || final.Managed {
		return errors.New("Could not verify the prepared printer identity and provider state.")
	}
	if final.Profile == "extended-multiace" && final.MultiACE != "" {
		return errors.New("The previous managed MultiACE service is still active.")
	}
	if _, code, err := a.p.run(firmwareSpaceCheck, nil, 10*time.Second); err != nil || code != 0 {
		return errors.New("An upgrade is active, a staging file exists, or the printer lacks space for the image and unpacked firmware.")
	}
	attemptID, err := markFirmwareUploadAttempt(dir, initial, final)
	if err != nil {
		return err
	}
	status("Staging verified firmware. Keep the printer idle and powered on.")
	sendErr := a.sendStagedFirmware(image, final, attemptID)
	var rejected *stageRejected
	if errors.As(sendErr, &rejected) {
		if archiveErr := archiveRejectedFirmwareAttempt(dir, initial, final, attemptID); archiveErr != nil {
			return fmt.Errorf("%v. The previous upload record still needs review: %w", rejected, archiveErr)
		}
		return rejected
	}
	if sendErr != nil {
		a.u.logf("Upload response: %s. Checking printer state.", shortErr(sendErr))
	}
	status("Waiting for the upgraded printer to restart…")
	after, err := a.reconnectFirmware(final, pw, 12*time.Minute)
	if err != nil {
		return fmt.Errorf("%w Recovery copy: %s", err, dir)
	}
	if err = a.verifyFirmwareTarget(after); err != nil {
		return err
	}
	status("Verifying the upgraded installation and checking obsolete files…")
	return a.cleanFirmwareResidue(initial, after, dir)
}

const firmwareSpaceCheck = `/usr/bin/python3 -IB -c 'import os,shutil,sys; sys.exit(int(os.path.lexists("/tmp/.system_upgrade.lock") or os.path.lexists("/userdata/web_upgrade.bin") or shutil.disk_usage("/userdata").free < 268389986*2+67108864))'`
