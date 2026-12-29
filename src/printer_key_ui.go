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
	type fields struct {
		serial, fp string
		apply      bool
	}
	done := make(chan fields, 1)
	u.gui(func() {
		w := fltk.NewWindow(680, 500, "Verify replacement printer key")
		w.SetColor(colWhite)
		w.SetModal()
		label(20, 20, 640, 90, fmt.Sprintf("Printer %s     Serial %s\nMAC %s\nReported firmware %s", change.Address, info.Serial, info.MAC, info.Build), 15, colText)
		label(20, 105, 640, 66, "Previous key: "+change.Previous+"\nOffered key: "+change.Presented, 14, colText)
		label(20, 178, 640, 65, "The printer reports these details over unauthenticated HTTP. Check its physical serial and obtain its SSH fingerprint independently from a trusted console or administrator.", 14, colBody)
		label(20, 250, 640, 22, "Serial on the physical printer", 14, colText)
		serial := fltk.NewInput(20, 274, 640, 35)
		u.themeInput(serial)
		label(20, 328, 640, 22, "Verified "+change.Algorithm+" fingerprint (SHA256:…)", 14, colText)
		fp := fltk.NewInput(20, 353, 640, 35)
		u.themeInput(fp)
		finish := func(result fields) { w.Hide(); done <- result }
		button(20, 436, 100, "Cancel", false).SetCallback(func() { finish(fields{}) })
		button(469, 436, 191, "Trust replacement", true).SetCallback(func() { finish(fields{serial.Value(), fp.Value(), true}) })
		w.SetCallback(func() { finish(fields{}) })
		w.End()
		w.Show()
		serial.TakeFocus()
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
		u.s2panel.show(toneOK, "Replacement key saved for this printer. Sign in to reconnect and verify it.")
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
