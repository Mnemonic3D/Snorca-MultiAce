package main

import (
	"errors"
	"fmt"
	"net"
	"sort"
	"strings"

	"github.com/pwiecz/go-fltk"
)

type printerEnrollmentInfo struct{ Serial, MAC, Build string }

func enrollmentInfo(ip string) (printerEnrollmentInfo, error) {
	var info printerEnrollmentInfo
	var sys struct {
		Result struct {
			System struct {
				Product struct {
					Machine string `json:"machine_type"`
					Serial  string `json:"serial_number"`
				} `json:"product_info"`
				Network map[string]struct {
					MAC string `json:"mac_address"`
				} `json:"network"`
			} `json:"system_info"`
		}
	}
	c := httpClient()
	if err := getJSON(c, "http://"+net.JoinHostPort(ip, "7125")+"/machine/system_info", &sys); err != nil {
		return info, err
	}
	product := sys.Result.System.Product
	if product.Machine != "Snapmaker U1" || !printableIdentity(product.Serial) {
		return info, errors.New("Printer serial unavailable")
	}
	info.Serial = product.Serial
	var macs []string
	for _, v := range sys.Result.System.Network {
		if addr, err := net.ParseMAC(v.MAC); err == nil {
			macs = append(macs, addr.String())
		}
	}
	sort.Strings(macs)
	info.MAC = strings.Join(macs, ", ")
	if info.MAC == "" {
		info.MAC = "Unavailable"
	}
	var status struct {
		Version struct {
			Items []struct{ Label, Value string }
		}
	}
	info.Build = "Unavailable"
	if getJSON(c, "http://"+net.JoinHostPort(ip, "80")+"/firmware-config/api/status", &status) == nil {
		for _, v := range status.Version.Items {
			if v.Label == "Version" && printableIdentity(v.Value) {
				info.Build = v.Value
			}
		}
	}
	return info, nil
}
func printableIdentity(s string) bool {
	if len(s) == 0 || len(s) > 96 {
		return false
	}
	for _, r := range s {
		if r < 33 || r > 126 {
			return false
		}
	}
	return true
}
func (a *app) reviewPrinterKey(change printerKeyChange) {
	u := a.u
	info, err := enrollmentInfo(change.Address)
	if err != nil {
		u.gui(func() { u.s2panel.show(toneStop, "Could not verify the printer identity. "+shortErr(err)) })
		return
	}
	trustedOnComputer := change.computerTrustCurrent()
	serialAlreadyVerified := trustedOnComputer && change.priorSerial != "" && change.priorSerial == info.Serial
	type fields struct {
		serial, fp string
		apply      bool
	}
	done := make(chan fields, 1)
	u.gui(func() {
		const width, height = 628, 448
		w := fltk.NewWindow(width, height, "Printer identity changed")
		w.SetColor(colWhite)
		w.SetModal()
		title := func(y int, text string) {
			label(24, y, width-48, 28, text, 21, colText).SetLabelFont(fltk.HELVETICA_BOLD)
		}
		page := fltk.NewGroup(0, 0, width, height)
		title(20, "Printer identity changed")
		intro := "A firmware update can change a printer’s security key. Before signing in, confirm this is your printer."
		if trustedOnComputer {
			intro = "Your computer already trusts this printer’s new connection. Confirm it is the same printer."
		}
		label(24, 57, width-48, 44, intro, 15, colBody)
		serialLabel := "1. Enter the serial number printed on your printer"
		if serialAlreadyVerified {
			serialLabel = "Your previously verified printer serial matches"
		}
		label(24, 111, width-48, 24, serialLabel, 15, colText).SetLabelFont(fltk.HELVETICA_BOLD)
		serial := fltk.NewInput(24, 140, width-48, 34)
		u.themeInput(serial)
		if serialAlreadyVerified {
			serial.SetValue(change.priorSerial)
			serial.Deactivate()
		}
		keyType := "ED25519"
		if change.Algorithm == "ecdsa-sha2-nistp256" {
			keyType = "ECDSA P-256"
		}
		keyTitle := "2. Paste the new key fingerprint (" + keyType + ")"
		keyHelp := "Get this key type’s full SHA256: value from a trusted printer console."
		if trustedOnComputer {
			keyTitle = "Connection already verified by your computer"
			keyHelp = "No fingerprint required. Verify the serial number printed on your printer to continue."
			if serialAlreadyVerified {
				keyHelp = "No fingerprint or serial entry needed. Confirm to continue with your previously verified printer."
			}
		}
		label(24, 195, width-48, 24, keyTitle, 15, colText).SetLabelFont(fltk.HELVETICA_BOLD)
		label(24, 223, width-48, 41, keyHelp, 14, colBody)
		fp := fltk.NewInput(24, 265, width-48, 34)
		u.themeInput(fp)
		if trustedOnComputer {
			fp.Hide()
		}
		message := label(24, 307, width-48, 32, "", 14, colRed)
		help := button(24, 346, 155, "How to verify", false)
		details := button(190, 346, 166, "Technical details", false)
		back := button(24, 398, 93, "Back", false)
		verify := button(447, 398, 157, "Verify printer", true)
		page.End()
		finish := func(result fields) { w.Hide(); done <- result }
		back.SetCallback(func() { finish(fields{}) })
		verify.SetCallback(func() {
			if problem := change.verificationProblem(info.Serial, serial.Value(), fp.Value()); problem != "" {
				message.SetLabel(problem)
				message.Redraw()
				return
			}
			finish(fields{serial.Value(), fp.Value(), true})
		})
		addPanel := func(opener *fltk.Button, heading, body string) {
			panel := fltk.NewGroup(0, 0, width, height)
			title(20, heading)
			label(24, 68, width-48, 309, body, 15, colBody)
			closePanel := button(24, 398, 93, "Back", false)
			panel.End()
			panel.Hide()
			opener.SetCallback(func() { page.Hide(); panel.Show(); closePanel.TakeFocus(); w.Redraw() })
			closePanel.SetCallback(func() { panel.Hide(); page.Show(); opener.TakeFocus(); w.Redraw() })
		}
		helpText := "Serial number\nRead the serial number on the printer’s physical label.\n\nKey fingerprint\nAsk the person who manages this printer for its current " + keyType + " SSH host key fingerprint. They can read it at the printer’s trusted local console or through an existing, independently verified connection.\n\nIf you cannot obtain the fingerprint, go back and leave verification. Your saved printer key stays unchanged."
		if trustedOnComputer {
			helpText = "Read the serial number on the printer’s physical label. The current connection matches the exact key saved by your computer. If you do not recognize this printer, choose Back and leave verification."
			if serialAlreadyVerified {
				helpText = "This matches the serial already verified by this installer and the current key saved by your computer. If this is your printer, confirm to reconnect. Otherwise choose Back."
			}
		}
		addPanel(help, "How to verify your printer", helpText)
		addPanel(details, "Technical details",
			fmt.Sprintf("The network reported these values. Use a separate trusted source to verify the printer.\n\nAddress: %s\nReported serial: %s\nReported firmware: %s\nNetwork hardware addresses: %s\n\nSaved key fingerprint:\n%s\n\nKey offered now (%s):\n%s", change.Address, info.Serial, info.Build, info.MAC, change.Previous, keyType, change.Presented))
		w.SetCallback(func() { finish(fields{}) })
		w.End()
		w.Show()
		if serialAlreadyVerified {
			verify.TakeFocus()
		} else {
			serial.TakeFocus()
		}
	})
	result := <-done
	if !result.apply {
		return
	}
	err = enrollPrinterKey(change, info.Serial, result.serial, result.fp)
	u.gui(func() {
		if err != nil {
			u.s2panel.show(toneStop, err.Error())
			return
		}
		u.s2panel.show(toneOK, "Printer identity verified. Choose Sign in to reconnect.")
	})
}

// This is a status hint for an operator. It never authorizes trust, cleanup or another upload.
func httpFirmwareRecoveryHint(ip, serial string) string {
	info, err := enrollmentInfo(ip)
	if err != nil || info.Serial != serial || info.Build != "rolling-1721d0f" {
		return ""
	}
	var version struct{ Web string }
	if getJSON(httpClient(), "http://"+net.JoinHostPort(ip, "80")+"/multiace/api/version", &version) != nil || version.Web != "2.01+6f11b089" {
		return ""
	}
	return " The printer reports the target firmware over HTTP. Enable SSH and verify its key to confirm the installation. Cleanup is pending."
}
