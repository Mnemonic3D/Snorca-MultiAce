package main

import (
	"github.com/pwiecz/go-fltk"
	"path/filepath"
	"runtime"
	"strings"
)

type firmwareView struct {
	firmwarePage                                                 *fltk.Group
	firmwareOpen, fwFile, fwVolume, fwAction, fwBack, fwDownload *fltk.Button
	fwFileName, fwVolumeName                                     *fltk.Box
	fwStatus                                                     *panel
	imagePath, volumePath                                        string
}

func pickFirmwareFile(directory bool) string {
	if runtime.GOOS == "windows" || directory {
		choice := fltk.NewNativeFileChooser()
		defer choice.Destroy()
		if directory {
			choice.SetType(fltk.NativeFileChooser_BROWSE_DIRECTORY)
			choice.SetTitle("Choose a recovery folder on an external drive")
		} else {
			choice.SetType(fltk.NativeFileChooser_BROWSE_FILE)
			choice.SetTitle("Choose the publisher’s firmware")
			choice.SetFilter("Firmware files\t*.{bin,zip}")
		}
		if choice.Show() != 0 || len(choice.Filenames()) != 1 {
			return ""
		}
		return choice.Filenames()[0]
	}
	path, ok := fltk.ChooseFile("Choose firmware ZIP or BIN", "*.{zip,bin}", "", false)
	if !ok {
		return ""
	}
	return path
}
func (u *ui) buildFirmwarePage() {
	v := &u.patches
	v.firmwarePage = fltk.NewGroup(0, 110, winW, winH-110)
	u.unifiedHeading("Upgrade printer firmware", "PAXX 2.2.0 build 1721d0f with MultiACE 2.01")
	v.fwFile = button(padX, 210, 148, "Use local file…", false)
	v.fwFileName = label(padX+160, 214, winW-padX*2-160, 30, "Official 2.01 bundle downloads during review.", 14, colGrey)
	v.fwFile.SetCallback(func() {
		if p := pickFirmwareFile(false); p != "" {
			v.imagePath = p
			v.fwFileName.SetLabel(filepath.Base(p))
			u.refreshFirmwareButtons()
		}
	})
	v.fwVolume = button(padX, 261, 148, "Recovery folder…", false)
	v.fwVolumeName = label(padX+160, 265, winW-padX*2-160, 30, "Choose a folder on an external recovery drive.", 14, colGrey)
	v.fwVolume.SetCallback(func() {
		if p := pickFirmwareFile(true); p != "" {
			v.volumePath = p
			v.fwVolumeName.SetLabel(p)
			u.refreshFirmwareButtons()
		}
	})
	v.fwStatus = newPanel(padX, 320, winW-2*padX, 152)
	u.unifiedFooter()
	v.fwBack = button(padX, navY, 80, "Back", false)
	v.fwBack.SetCallback(func() { u.showUnifiedFeatures(v.report, false, v.statusErr) })
	v.fwDownload = button(padX+95, navY, 172, "Publisher guide", false)
	v.fwDownload.SetCallback(func() {
		if err := openIssuePage(firmwarePublisher); err != nil {
			v.fwStatus.show(toneStop, firmwarePublisher)
		}
	})
	v.fwAction = button(winW-196, navY, 172, "Review upgrade", true)
	v.fwAction.SetCallback(u.reviewFirmware)
	v.firmwarePage.End()
}
func (u *ui) openFirmware() {
	u.show(pageFirmware)
	u.refreshFirmwareButtons()
	v := &u.patches
	v.fwStatus.show(toneInfo, "Checking the connected printer…")
	u.app.work(func() {
		s, err := u.app.firmwareRead()
		u.gui(func() {
			if err != nil {
				v.fwStatus.show(toneStop, err.Error())
				return
			}
			if s.target() {
				v.fwStatus.show(toneOK, "The required 2.01 firmware is running. Review to verify its installed files.")
				return
			}
			note := "Detected " + s.Build + " with MultiACE " + s.MultiACE + ".\nSupported sources: managed 750ff7f + 2.00 (fc2142e0); standalone 2.1.2 build 25 or 9ebad4a + 1.99 (50a9d549), 1.99.1 (931800f6), or 2.00 (cb9d1305)."
			if supportedFirmwareSource(s) {
				v.fwStatus.show(toneInfo, note+" The installer checks the printer’s update reservation before staging.")
			} else {
				v.fwStatus.show(toneStop, note+" This combination cannot be upgraded here.")
			}
		})
	})
}
func (u *ui) refreshFirmwareButtons() {
	v := &u.patches
	if v.firmwareOpen == nil || v.fwAction == nil {
		return
	}
	for _, b := range []*fltk.Button{v.firmwareOpen, v.fwFile, v.fwVolume, v.fwBack, v.fwDownload, v.fwAction} {
		if u.busy {
			b.Deactivate()
		} else {
			b.Activate()
		}
	}
	if v.volumePath == "" {
		v.fwAction.Deactivate()
	}
}
func (u *ui) reviewFirmware() {
	a := u.app
	v := &u.patches
	path, volume, pw := v.imagePath, v.volumePath, u.pwIn.Value()
	a.work(func() {
		status := func(msg string) { u.gui(func() { v.fwStatus.show(toneInfo, msg) }) }
		a.firmwareRecoveryRoot = volume
		err := a.firmwareWorkflow(path, pw, status)
		var final UnifiedReport
		if err == nil {
			final, err = a.unifiedStatus()
		}
		u.gui(func() {
			if err != nil {
				v.fwStatus.show(toneStop, err.Error())
			} else {
				v.report = final
				v.statusErr = nil
				v.restoring = false
				v.fwBack.SetLabel("Patches")
				v.fwStatus.show(toneOK, "Verified PAXX 2.2.0 with MultiACE 2.01. Select Patches to review Snorca features.")
			}
		})
		if err != nil {
			u.logf("Firmware: %s", strings.TrimSpace(err.Error()))
		}
	})
}
