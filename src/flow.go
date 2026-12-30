package main

import (
	"errors"
)

type app struct {
	u                    *ui
	p                    *printer
	ip                   string
	waitSeconds          int
	firmwareRecoveryRoot string
}

const nothingMore = " Nothing more was changed."

// work runs fn in the background with the buttons locked, so the window stays responsive.
func (a *app) work(fn func()) {
	if a.u.busy {
		return
	}
	a.u.busy = true
	go func() {
		a.u.setBusy(true)
		defer a.u.setBusy(false)
		fn()
	}()
}

// ---------- step 1 ----------

func (a *app) checkPrinter() {
	raw := a.u.ipIn.Value()
	a.work(func() {
		u := a.u
		u.gui(func() {
			for _, l := range u.s1lines {
				l.set(iconNone, "")
			}
			u.s1msg.hide()
			u.s1ok.hide()
			u.next1.Deactivate()
			a.ip = "" // only a printer that passes this check can be used in step 2
		})
		ip, err := parseAddress(raw)
		if err != nil {
			u.gui(func() { u.s1lines[0].set(iconBad, "Not an IP address"); u.s1msg.show(toneStop, err.Error()) })
			return
		}
		u.logf("Step 1: checking %s (no sign-in, read-only)", ip)
		u.gui(func() { u.s1lines[0].set(iconNone, "Asking the printer at "+ip+"...") })
		r := probeMoonraker(ip, u.logf)
		ok := true
		u.gui(func() {
			if !r.Answered {
				u.s1lines[0].set(iconBad, "No printer answered at "+ip)
				u.s1msg.show(toneStop, "Nothing answered at this address. Check the IP address on the touch screen (Settings, Network) and that this computer is on the same network as the printer. Nothing was changed.")
				ok = false
				return
			}
			u.s1lines[0].set(iconNone, "")
			found := "Snapmaker U1 found."
			if r.IsU1 != 1 {
				found = "A printer answered at this address."
			}
			idle := "Printer is idle."
			switch r.PrintState {
			case "standby", "complete", "cancelled", "error":
			case "printing", "paused":
				u.s1lines[0].set(iconBad, "Printer is "+r.PrintState)
				u.s1msg.show(toneStop, "Stopped: the printer is "+r.PrintState+". Wait until it is idle, then press Check printer again. Nothing was changed.")
				ok = false
			default:
				idle = "Its print state could not be read here; the installer asks again after you sign in."
			}
			if ok {
				u.s1ok.show(toneOK, found+"\n"+idle+"\nClick Next for the next step.")
				a.ip = ip
				u.next1.Activate()
			}
		})
	})
}

func (a *app) toStep2() {
	if a.u.busy || a.ip == "" {
		return
	}
	current, err := parseAddress(a.u.ipIn.Value())
	if err != nil || current != a.ip {
		a.checkPrinter()
		return
	}
	a.resetStep2()
	a.u.show(2)
	a.u.pwIn.TakeFocus()
}

func (a *app) resetStep2() {
	u := a.u
	for _, line := range u.s2lines {
		line.set(iconNone, "")
	}
	u.s2panel.hide()

}

func (a *app) backToStep1() {
	if a.u.busy {
		return
	}
	a.p.close()
	a.u.pwIn.SetValue("")
	if a.ip != "" {
		a.u.next1.Activate() // the printer was already checked; Next works again without a new check
	}
	a.u.show(1)
}

// ---------- step 2: sign in and check ----------

func (a *app) signIn() {
	pw := a.u.pwIn.Value()
	a.work(func() {
		u := a.u
		if pw == "" {
			u.gui(func() { u.s2panel.show(toneStop, "Type the printer's root password first.") })
			return
		}
		u.gui(func() { a.resetStep2(); u.s2lines[0].set(iconDot, "Signing in to "+a.ip+"...") })
		u.logf("Step 2: signing in to %s", a.ip)
		if err := a.p.connect(a.ip, pw, u.ask, false); err != nil {
			var change *printerKeyChange
			if errors.As(err, &change) && change.canReview() {
				u.logf("Sign-in paused because the saved printer identity changed.")
				u.gui(func() {
					u.s2lines[0].set(iconBad, "Not signed in")
					u.s2panel.show(toneStop, "Printer identity changed. Verify this printer before signing in.")
				})
				a.reviewPrinterKey(*change)
			} else {
				a.showConnError(err)
			}
			return
		}
		u.gui(func() { u.s2lines[0].set(iconDot, "Checking printer compatibility…") })
		report, err := a.unifiedStatus()
		u.logUnifiedReport(report, err)
		u.gui(func() {
			if err != nil && report.Version == "" {
				u.showUnifiedFeatures(report, false, err)
				return
			}
			u.patches.selected = make(map[string]bool)
			u.showUnifiedFeatures(report, false, err)
		})
	})
}

func (a *app) showConnError(err error) {
	u := a.u
	u.logf("Sign-in failed: %v", err)
	var ce *connError
	msg := "Stopped: could not sign in to the printer (" + shortErr(err) + ")." + nothingMore
	if errors.As(err, &ce) {
		switch ce.kind {
		case "refused":
			msg = "Stopped: the printer at " + a.ip + " did not accept a sign-in connection (SSH, port 22). SSH may be switched off in the PAXX extended firmware settings." + nothingMore
		case "unreachable":
			msg = "Stopped: could not reach the printer at " + a.ip + ". Check that it is switched on and on the same network." + nothingMore
		case "key":
			msg = "SSH identity could not be verified. Open Show details for the fingerprints."
		case "auth":
			msg = "The password was not accepted. Check it and press Sign in again." + nothingMore
		case "closed":
			msg = "Stopped: the printer closed the connection during sign-in (" + shortErr(ce.err) + ")." + nothingMore
		}
	}
	u.gui(func() {
		u.s2lines[0].set(iconBad, "Not signed in")
		u.s2panel.show(toneStop, msg)
	})
}
