package main

import (
	_ "embed"
	"fmt"
	"strings"
	"time"
)

//go:embed payload/pressure-advance.py
var pressureScript string

//go:embed payload/multiace-pressure-advance-1.27b.patch
var pressurePatch []byte

func (a *app) pressureCommand(action string) (string, bool) {
	script := "'" + strings.ReplaceAll(pressureScript, "'", "'\"'\"'") + "'"
	out, code, err := a.p.run("/usr/bin/python3 -c "+script+" "+action, pressurePatch, 240*time.Second)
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
		u.pressureInstallReady = ok && msg == "available"
		u.pressureRemoveReady = ok && msg == "installed"
		if !ok {
			u.pressurePanel.show(toneStop, msg)
		} else if u.pressureRemoveReady {
			u.pressurePanel.show(toneOK, "Per-tool Pressure Advance is installed.")
		} else {
			u.pressurePanel.show(toneInfo, "Compatible multiACE 1.27b backend found.")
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
		if !u.ask(question+" The multiACE web service will briefly restart.", button, "Cancel") {
			return
		}
		u.gui(func() { u.pressurePanel.show(toneInfo, "Checking the printer and restarting multiACE…") })
		msg, ok := a.pressureCommand(action)
		u.gui(func() {
			if !ok {
				u.pressurePanel.show(toneStop, msg)
				return
			}
			u.pressureInstallReady = !install
			u.pressureRemoveReady = install
			if install {
				u.pressurePanel.show(toneOK, "Per-tool Pressure Advance is installed. Select Tool 1–4 in Snorca’s Print dialog.")
			} else {
				u.pressurePanel.show(toneOK, "The original multiACE backend was restored.")
			}
		})
	})
}
