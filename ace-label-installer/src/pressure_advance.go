package main

import (
	_ "embed"
	"encoding/json"
	"fmt"
	"strings"
	"time"
)

//go:embed payload/pressure-advance.py
var pressureScript string

//go:embed payload/multiace-pressure-advance-1.27b.patch
var pressurePatch127 string

//go:embed payload/multiace-pressure-advance-1.97.patch
var pressurePatch197 string

//go:embed payload/multiace-pressure-advance-1.97-ace.patch
var pressurePatch197ACE string

//go:embed payload/multiace-pressure-advance-1.97-rc1.patch
var pressurePatch197RC1 string

//go:embed payload/multiace-pressure-advance-1.97-ace-rc1.patch
var pressurePatch197ACERC1 string

func (a *app) pressureCommand(action string) (string, bool) {
	patches, err := json.Marshal(map[string]string{
		"1.27b": pressurePatch127, "1.97": pressurePatch197, "1.97-ace": pressurePatch197ACE,
		"1.97-rc1": pressurePatch197RC1, "1.97-ace-rc1": pressurePatch197ACERC1,
	})
	if err != nil {
		return err.Error(), false
	}
	// Dropbear limits the exec command to 9000 bytes. Read the bundled program
	// from stdin first, leaving the patch JSON for its normal command-line entry.
	cmd := fmt.Sprintf("/usr/bin/python3 -c 'import sys; exec(compile(sys.stdin.buffer.read(%d), \"<snorca-pressure-advance>\", \"exec\"))' %s", len(pressureScript), action)
	input := append([]byte(pressureScript), patches...)
	out, code, err := a.p.run(cmd, input, 240*time.Second)
	msg := strings.TrimSpace(out)
	if err != nil {
		return "Could not verify the result. Sign in again to check the backend. " + shortErr(err), false
	}
	if msg == "" {
		msg = fmt.Sprintf("The printer did not report a result (exit %d).", code)
	}
	a.u.logf("Pressure Advance %s: %s", action, oneLine(msg))
	return msg, code == 0
}

func (a *app) preparePressure() {
	u := a.u
	msg, ok := a.pressureCommand("status")
	u.gui(func() {
		u.show(4)
		state, version, valid := strings.Cut(msg, " ")
		valid = valid && (version == "1.27b" || version == "1.97") && (state == "available" || state == "installed" || state == "repair" || state == "upgrade" || state == "pending-install" || state == "pending-restore" || state == "locked-stock" || state == "locked-modified")
		u.pressureInstallReady = ok && valid && (state == "available" || state == "repair" || state == "upgrade" || state == "pending-restore")
		u.pressureRemoveReady = ok && valid && (state == "installed" || state == "repair" || state == "upgrade" || state == "pending-install" || state == "locked-modified")
		if !ok {
			u.pressurePanel.show(toneStop, msg)
		} else if !valid {
			u.pressurePanel.show(toneStop, "Unexpected Pressure Advance status. Sign in again.")
		} else if state == "locked-stock" || state == "locked-modified" {
			u.pressurePanel.show(toneStop, "This U1 clears system changes at boot. Enable persistence in PAXX, reboot, and sign in again to install the 1.97 update.")
		} else if state == "pending-install" || state == "pending-restore" {
			u.pressurePanel.show(toneInfo, "Files match the requested state on disk. Reboot the idle U1, then sign in again to verify multiACE and Klipper.")
		} else if state == "upgrade" {
			u.pressurePanel.show(toneInfo, "Earlier U1 Pressure Advance add-on found. Install the update to support hand-fed toolheads, or restore the original firmware files.")
		} else if state == "repair" {
			u.pressurePanel.show(toneInfo, "multiACE "+version+" needs repair. Reapply the update or restore the original backend.")
		} else if u.pressureRemoveReady {
			u.pressurePanel.show(toneOK, "Per-tool Pressure Advance is installed on multiACE "+version+".")
		} else {
			u.pressurePanel.show(toneInfo, "Compatible multiACE "+version+" backend found.")
		}
	})
}

func (a *app) changePressure(install bool) {
	a.work(func() {
		u := a.u
		action, button, question := "remove", "Restore original", "Restore the original multiACE backend?"
		if install {
			action, button, question = "install", "Install", "Install per-tool Pressure Advance on this printer?"
		}
		if !u.ask(question+" On 1.27b the web service restarts. On 1.97 reboot the idle printer afterward.", button, "Cancel") {
			return
		}
		u.gui(func() { u.pressurePanel.show(toneInfo, "Checking the printer and updating the files…") })
		msg, ok := a.pressureCommand(action)
		u.gui(func() {
			if !ok {
				u.pressurePanel.show(toneStop, msg)
				return
			}
			u.pressureInstallReady = !install
			u.pressureRemoveReady = install
			if strings.HasPrefix(msg, "pending-") {
				u.pressurePanel.show(toneInfo, "Files verified on disk. Reboot the idle U1, then sign in again to verify both services before printing.")
			} else if install {
				u.pressurePanel.show(toneOK, "Per-tool Pressure Advance is installed. Select Tool 1–4 in Snorca’s Print dialog.")
			} else {
				u.pressurePanel.show(toneOK, "The original multiACE backend was restored.")
			}
		})
	})
}
