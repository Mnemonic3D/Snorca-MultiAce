package main

import (
	"os/exec"
	"runtime"
	"strings"
	"time"

	"github.com/pwiecz/go-fltk"
)

const (
	pageFeatures  = 5
	pageResults   = 6
	pageSupport   = 7
	pageFirmware  = 8
	themeRounded  = fltk.FREE_BOXTYPE
	themeInputBox = themeRounded + 1
)

const (
	issueMultiACE = "https://github.com/decay71/multiACE/issues"
	issuePAXX     = "https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/issues"
	issueSnorca   = "https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml"
)

var patchSpecs = [...]struct {
	id, name, description string
}{
	{"compat", "Snorca Multi-Ace slicer compatibility", "Adds per-tool Pressure Advance and loaded hand-fed tool support without an ACE."},
	{"speed", "Faster direct-feed preparation", "Shortens preparation when every selected material uses a direct feeder."},
	{"gzip", "Compressed uploads", "Reduces transfer size. On supported MultiACE 2.01, allows resource-checked larger G-code files."},
	{"screen", "Touchscreen ACE labels", "Adds ACE labels to the supported U1 touchscreen."},
}

type featureRow struct {
	panel          *fltk.Box
	check          *fltk.Button
	detail, status *fltk.Box
}

type unifiedUI struct {
	features, result, support *fltk.Group
	firmwareView
	target, featureHeading, identity   *fltk.Box
	featureNote, resultTitle, helpNote *fltk.Box
	resultMessage                      *panel
	working                            *fltk.Box
	progress                           *patchProgress
	resultIdentity, resultNotice       *fltk.Box
	resultNames, resultStates          [len(patchSpecs)]*fltk.Box
	rows                               [len(patchSpecs)]featureRow
	stepTitles, stepLines              [3]*fltk.Box
	help, action, restoreCompat, back  *fltk.Button
	secondary, reboot, recheck, done   *fltk.Button
	resultBack, screenOnly             *fltk.Button
	report                             UnifiedReport
	statusErr                          error
	selected                           map[string]bool
	page, previous                     int
	restoring                          bool
}

func installThemeBoxes() {
	fltk.SetBoxType(themeRounded, func(x, y, w, h int, color fltk.Color) {
		drawRounded(x, y, w, h, 8, color)
	}, 3, 3, 6, 6)
	fltk.SetBoxType(themeInputBox, func(x, y, w, h int, color fltk.Color) {
		drawRounded(x, y, w, h, 8, fltk.Color(0x899ab000))
		drawRounded(x+1, y+1, w-2, h-2, 7, color)
	}, 9, 4, 18, 8)
}

func drawRounded(x, y, w, h, radius int, color fltk.Color) {
	r := min(radius, w/2, h/2)
	if r < 1 {
		fltk.DrawRectfWithColor(x, y, w, h, color)
		return
	}
	fltk.DrawRectfWithColor(x+r, y, w-2*r, h, color)
	fltk.DrawRectfWithColor(x, y+r, w, h-2*r, color)
	fltk.SetDrawColor(color)
	for _, cx := range []int{x, x + w - 2*r} {
		for _, cy := range []int{y, y + h - 2*r} {
			fltk.DrawPie(cx, cy, 2*r, 2*r, 0, 360)
		}
	}
}

func (u *ui) themeInput(input interface {
	SetBox(fltk.BoxType)
	SetColor(fltk.Color)
}) {
	input.SetBox(themeInputBox)
	input.SetColor(colWhite)
}

func (u *ui) unifiedHeading(title, detail string) *fltk.Box {
	heading := label(padX, 127, winW-2*padX, 38, title, 25, colText)
	heading.SetLabelFont(fltk.HELVETICA_BOLD)
	if detail != "" {
		label(padX, 170, winW-2*padX, 32, detail, 14, colGrey)
	}
	return heading
}

func (u *ui) unifiedFooter() {
	divider := fltk.NewBox(fltk.FLAT_BOX, padX, 491, winW-2*padX, 1)
	divider.SetColor(fltk.Color(0xd9e1ec00))
}

func (u *ui) buildUnifiedHeader() {
	v := &u.patches
	v.help = button(winW-92, 10, 68, "Help", false)
	v.help.SetLabelSize(13)
	v.help.SetCallback(func() {
		if v.page != pageSupport {
			v.previous = v.page
			v.helpNote.SetLabel("")
			u.show(pageSupport)
		} else {
			u.show(v.previous)
		}
	})
	for i, name := range []string{"Connect", "Choose patches", "Install"} {
		x := padX + i*215
		v.stepTitles[i] = label(x, 72, 197, 21, name, 13, colGrey)
		v.stepLines[i] = fltk.NewBox(fltk.FLAT_BOX, x, 102, 197, 2)
	}
}

func (u *ui) hideUnifiedPages() {
	v := &u.patches
	v.firmwarePage.Hide()
	v.features.Hide()
	v.result.Hide()
	v.support.Hide()
}

func (u *ui) setUnifiedStep(page int) {
	v := &u.patches
	v.page = page
	stage := 0
	switch page {
	case pageFirmware, pageFeatures:
		stage = 1
	case pageResults:
		stage = 2
	case pageSupport:
		stage = -1
	}
	for i, title := range v.stepTitles {
		line := v.stepLines[i]
		if stage == -1 {
			title.Hide()
			line.Hide()
			continue
		}
		title.Show()
		line.Show()
		title.SetLabelColor(colGrey)
		title.SetLabelFont(fltk.HELVETICA)
		line.SetColor(fltk.Color(0xd9e1ec00))
		if stage == i {
			title.SetLabelColor(colBlue)
			title.SetLabelFont(fltk.HELVETICA_BOLD)
			line.SetColor(colBlue)
		}
	}
}

func (u *ui) buildUnifiedPages() {
	v := &u.patches
	v.selected = make(map[string]bool)
	v.features = fltk.NewGroup(0, 110, winW, winH-110)
	v.featureHeading = u.unifiedHeading("Choose printer patches", "")
	v.identity = label(padX, 169, winW-2*padX, 35, "", 14, colGrey)
	label(padX, 264, winW-2*padX, 21, "Optional features", 14, colText).SetLabelFont(fltk.HELVETICA_BOLD)
	for i, spec := range patchSpecs {
		y := 203
		if i > 0 {
			y = 285 + (i-1)*56
		}
		row := &v.rows[i]
		row.panel = fltk.NewBox(themeRounded, padX, y, winW-2*padX, 50)
		row.panel.SetColor(colLight)
		x := padX + 14
		if i > 0 {
			row.check = button(padX+10, y+10, 28, "", false)
			row.check.Resize(padX+10, y+10, 28, 28)
			row.check.SetLabelSize(17)
			id := spec.id
			row.check.SetDrawHandler(func(func()) { drawFeatureCheck(row.check, v.selected[id]) })
			row.check.SetCallback(func() {
				v.selected[id] = !v.selected[id]
				u.refreshUnifiedControls()
			})
			row.check.SetTooltip(spec.name)
			x += 35
		}
		label(x, y+5, winW-x-142, 23, spec.name, 15, colText).SetLabelFont(fltk.HELVETICA_BOLD)
		row.detail = label(x, y+28, winW-x-padX-11, 18, spec.description, 12, colGrey)
		row.status = label(winW-155, y+7, 117, 19, "", 12, colGrey)
		row.status.SetAlign(fltk.ALIGN_INSIDE | fltk.ALIGN_RIGHT | fltk.ALIGN_TOP)
		row.status.SetLabelFont(fltk.HELVETICA_BOLD)
	}
	v.screenOnly = button(winW-295, 399, 142, "Install labels only", false)
	v.screenOnly.Resize(winW-295, 399, 142, 24)
	v.screenOnly.SetLabelSize(12)
	v.screenOnly.SetCallback(func() { u.runUnifiedChanges("screen-only", nil) })
	v.featureNote = label(padX, 451, winW-2*padX, 34, "", 13, colGrey)
	u.unifiedFooter()
	const (
		footerGap    = 10
		backWidth    = 90
		upgradeWidth = 155
		actionWidth  = 160
		restoreX     = padX + backWidth + footerGap
		actionX      = winW - padX - actionWidth
		upgradeX     = actionX - footerGap - upgradeWidth
	)
	v.back = button(padX, navY, backWidth, "Back", false)
	v.back.SetCallback(func() {
		if v.restoring {
			u.showUnifiedFeatures(v.report, false, v.statusErr)
			return
		}
		u.app.backToStep1()
	})
	v.secondary = button(restoreX, navY, 143, "Restore options", false)
	v.secondary.SetCallback(func() {
		clear(v.selected)
		u.showUnifiedFeatures(v.report, true, v.statusErr)
	})
	v.restoreCompat = button(restoreX, navY, upgradeX-footerGap-restoreX, "Restore compatibility…", false)
	v.restoreCompat.SetCallback(func() { u.runUnifiedChanges("restore", []string{"compat"}) })
	v.action = button(actionX, navY, actionWidth, "Install patches", true)
	v.action.SetCallback(u.onUnifiedFeatureAction)
	v.firmwareOpen = button(upgradeX, navY, upgradeWidth, "Firmware upgrade", false)
	v.firmwareOpen.SetCallback(u.openFirmware)
	v.features.End()
	u.buildFirmwarePage()

	v.result = fltk.NewGroup(0, 110, winW, winH-110)
	v.resultTitle = u.unifiedHeading("Printer patch results", "")
	v.resultIdentity = label(padX, 169, winW-2*padX, 35, "", 14, colGrey)
	v.resultMessage = newPanel(padX, 206, winW-2*padX, 85)
	v.working = fltk.NewBox(fltk.NO_BOX, padX, 206, winW-2*padX, 85)
	v.working.SetDrawHandler(func(func()) { v.drawPatchProgress() })
	v.working.Hide()
	for i, spec := range patchSpecs {
		y := 304 + i*31
		v.resultNames[i] = label(padX+12, y, 415, 23, spec.name, 14, colText)
		v.resultStates[i] = label(456, y, 198, 23, "", 14, colGrey)
	}
	v.resultNotice = label(padX, 440, winW-2*padX, 44, "", 13, colGrey)
	u.unifiedFooter()
	v.resultBack = button(padX, navY, 90, "Back", false)
	v.resultBack.SetCallback(func() { u.showUnifiedFeatures(v.report, false, v.statusErr) })
	v.recheck = button(padX+100, navY, 158, "Check status again", false)
	v.recheck.SetCallback(func() { u.verifyUnified(false) })
	v.reboot = button(winW-196, navY, 172, "Reboot and verify", true)
	v.reboot.SetCallback(func() { u.verifyUnified(true) })
	v.done = button(winW-132, navY, 108, "Done", true)
	v.done.SetCallback(u.onClose)
	v.result.End()

	v.support = fltk.NewGroup(0, 110, winW, winH-110)
	u.unifiedHeading("Where to report an issue", "Mnemonic3D maintains this installer and the Snorca Multi-Ace slicer fork.")
	for i, link := range []struct{ title, detail, caption, url string }{
		{"Mnemonic3D · Snorca Multi-Ace", "Report bugs in this installer, its patches, or our slicer fork.", "Report a bug", issueSnorca},
		{"MultiACE firmware", "Report MultiACE firmware bugs to decay71’s project.", "Open MultiACE", issueMultiACE},
		{"PAXX extended firmware", "Report PAXX firmware bugs to the PAXX project.", "Open PAXX", issuePAXX},
	} {
		y := 204 + i*75
		box := fltk.NewBox(themeRounded, padX, y, winW-2*padX, 65)
		box.SetColor(colLight)
		label(padX+15, y+9, 470, 25, link.title, 15, colText).SetLabelFont(fltk.HELVETICA_BOLD)
		label(padX+15, y+35, 450, 23, link.detail, 13, colGrey)
		link := link
		b := button(winW-189, y+13, 151, link.caption, false)
		b.SetTooltip(link.url)
		b.SetCallback(func() {
			if err := openIssuePage(link.url); err != nil {
				v.helpNote.SetLabel("Could not open a browser. " + link.url)
			}
		})
	}
	label(padX, 431, winW-2*padX, 25, "MultiACE may limit who can open an issue on its GitHub page.", 13, colGrey)
	v.helpNote = label(padX, 458, winW-2*padX, 30, "", 13, colGrey)
	u.unifiedFooter()
	button(winW-132, navY, 108, "Back", true).SetCallback(func() { u.show(v.previous) })
	v.support.End()
}

func drawFeatureCheck(b *fltk.Button, selected bool) {
	x, y := b.X()+3, b.Y()+3
	bg, border := colWhite, fltk.Color(0x899ab000)
	if !b.IsActive() {
		bg, border = colLight, fltk.Color(0xd9e1ec00)
	} else if selected {
		bg, border = colBlue, colBlue
	}
	drawRounded(x, y, 22, 22, 4, border)
	drawRounded(x+1, y+1, 20, 20, 3, bg)
	if selected && b.IsActive() {
		fltk.SetDrawColor(colWhite)
		fltk.SetLineStyle(fltk.SOLID, 2)
		fltk.DrawLine(x+5, y+11, x+9, y+15)
		fltk.DrawLine(x+9, y+15, x+17, y+7)
		fltk.SetLineStyle(fltk.SOLID, 0)
	}
	if b.HasFocus() {
		fltk.DrawFocusRect(b.X(), b.Y(), b.W(), b.H())
	}
}

func openIssuePage(url string) error {
	// The three compile-time GitHub URLs are the only values passed to this launcher.
	cmd := exec.Command("xdg-open", url)
	if runtime.GOOS == "windows" {
		cmd = exec.Command("rundll32.exe", "url.dll,FileProtocolHandler", url)
	}
	if err := cmd.Start(); err != nil {
		return err
	}
	go func() { _ = cmd.Wait() }()
	return nil
}

func (v *unifiedUI) targetIdentity(ip string) string {
	identity := "Snapmaker U1  ·  " + ip
	if v.report.Version != "" {
		identity += "  ·  MultiACE " + v.report.Version
	}
	if v.report.Firmware != "" {
		identity += "  ·  " + v.report.Firmware
	}
	return identity
}

func (u *ui) showUnifiedFeatures(report UnifiedReport, restoring bool, err error) {
	v := &u.patches
	v.report, v.restoring, v.statusErr = report, restoring, err
	v.identity.SetLabel(v.targetIdentity(u.app.ip))
	title := "Choose printer patches"
	if restoring {
		title = "Restore printer patches"
	} else if !identifiable(report) {
		title = "Printer firmware is unsupported"
	}
	v.featureHeading.SetLabel(title)
	u.show(pageFeatures)
	u.refreshUnifiedControls()
}

func canInstallFeature(state string) bool {
	return state == "available" || state == "repair" || state == "upgrade" || state == "pending-restore"
}

func canRestoreFeature(state string) bool {
	return state == "installed" || state == "repair" || state == "upgrade" || state == "pending-install" || state == "locked-modified"
}

func identifiable(report UnifiedReport) bool {
	_, checked := report.Features["compat"]
	return checked && report.Version != ""
}

func displayPatchState(state string) string {
	switch state {
	case "available":
		return "Available"
	case "installed":
		return "Installed"
	case "pending-install":
		return "Staged"
	case "pending-restore":
		return "Restore staged"
	case "repair":
		return "Repair available"
	case "upgrade":
		return "Update available"
	case "blocked-persistence", "locked-stock", "locked-modified":
		return "Persistence needed"
	case "active":
		return "Active"
	case "restored":
		return "Restored"
	case "files-verified":
		return "Files verified"
	case "verification-failed":
		return "Verification failed"
	default:
		return "Unavailable"
	}
}

func (u *ui) refreshUnifiedControls() {
	v := &u.patches
	u.refreshFirmwareButtons()
	if u.busy {
		v.help.Deactivate()
		v.back.Deactivate()
		v.action.Deactivate()
		v.secondary.Deactivate()
		v.restoreCompat.Deactivate()
		v.screenOnly.Deactivate()
		v.resultBack.Deactivate()
		v.recheck.Deactivate()
		v.reboot.Deactivate()
		v.done.Deactivate()
		for _, row := range v.rows {
			if row.check != nil {
				row.check.Deactivate()
			}
		}
		return
	}
	v.help.Activate()
	v.back.Activate()
	v.recheck.Activate()
	v.resultBack.Activate()
	if v.report.Idle && v.report.Reboot && !screenRestartPending(v.report) {
		v.reboot.Activate()
	} else {
		v.reboot.Deactivate()
	}
	v.done.Activate()
	if v.page != pageFeatures {
		return
	}
	known := identifiable(v.report)
	compat := v.report.Features["compat"].State
	allowed := known && compat != "unsupported" && v.report.Persistent && v.report.Idle && v.statusErr == nil
	canInstall := allowed && (canInstallFeature(compat) || compat == "installed" || compat == "pending-install")
	canRestore := false
	anyChange := canInstallFeature(compat)
	for i, spec := range patchSpecs {
		row := v.rows[i]
		entry := v.report.Features[spec.id]
		state := entry.State
		enabled := canInstall && canInstallFeature(state)
		switch {
		case i == 0:
			if canInstallFeature(state) && !v.restoring {
				row.status.SetLabel("Required")
			} else {
				row.status.SetLabel(displayPatchState(state))
			}
		case v.restoring:
			enabled = allowed && canRestoreFeature(state)
			fallthrough
		default:
			marked := enabled && v.selected[spec.id]
			if !enabled {
				v.selected[spec.id] = false
				row.check.Deactivate()
			} else {
				row.check.Activate()
			}
			row.check.Redraw()
			row.status.SetLabel(displayPatchState(state))
			if marked {
				row.status.SetLabel("Selected")
				anyChange = true
			}
		}
		row.panel.SetColor(colLight)
		if i == 0 && canInstall && !v.restoring {
			row.panel.SetColor(fltk.Color(0xedf4ff00))
		}
		if canRestoreFeature(state) {
			canRestore = true
		}
		text := spec.description
		if !known {
			text = "Requires a recognized MultiACE firmware build."
		} else if state == "unsupported" || state == "blocked-persistence" || state == "locked-stock" {
			if entry.Detail != "" && len(entry.Detail) <= 90 && !strings.ContainsRune(entry.Detail, '\n') {
				text = entry.Detail
			} else {
				text = "Unavailable for this printer configuration. See details."
			}
		}
		row.detail.SetLabel(text)
	}
	note := "The installer saves a restore point before applying the selected patches."
	if v.restoring {
		note = "Restoring compatibility preserves compressed uploads unless you choose to restore them separately."
	}
	switch {
	case v.statusErr != nil:
		note = "The compatibility check reported a problem. See details before making changes."
	case !known:
		note = "No patches can be applied to this firmware."
	case !v.report.Persistent:
		note = "Enable persistent changes in the printer’s PAXX firmware, then reconnect."
	case !v.report.Idle:
		note = "Wait for the printer to become idle, then check its status again."
	case v.report.Reboot:
		note = "Previously staged changes still need verification after restart."
	case !canInstall && !v.restoring:
		note = "The required compatibility patch is unavailable for this printer. See details."
	}
	v.featureNote.SetLabel(note)

	v.screenOnly.Hide()
	if !v.restoring && v.report.ScreenOnlyTarget && allowed && canInstallFeature(v.report.Features["screen"].State) && !v.report.Reboot {
		v.screenOnly.Show()
		v.screenOnly.Activate()
	}
	v.secondary.Hide()
	v.restoreCompat.Hide()
	if !v.restoring && allowed && canRestore {
		v.secondary.Show()
		v.secondary.Activate()
	}
	if v.restoring && allowed && canRestoreFeature(compat) {
		v.restoreCompat.Show()
		v.restoreCompat.Activate()
	}
	v.action.Deactivate()
	v.action.SetLabel("Install patches")
	if v.restoring {
		v.action.SetLabel("Restore selected")
		if anyChange && v.anyOptionalSelected() {
			v.action.Activate()
		}
	} else if canInstall && anyChange {
		v.action.Activate()
	} else if known {
		v.action.SetLabel("View status")
		v.action.Activate()
	}
	v.features.Redraw()
}

func (v *unifiedUI) anyOptionalSelected() bool {
	for _, spec := range patchSpecs[1:] {
		if v.selected[spec.id] {
			return true
		}
	}
	return false
}

func (u *ui) onUnifiedFeatureAction() {
	v := &u.patches
	var selected []string
	for _, spec := range patchSpecs[1:] {
		if v.selected[spec.id] {
			selected = append(selected, spec.id)
		}
	}
	if !v.restoring && v.action.Label() == "View status" {
		u.showUnifiedResult(v.report, v.statusErr)
		return
	}
	action := "install"
	if v.restoring {
		action = "restore"
	}
	u.runUnifiedChanges(action, selected)
}

func (u *ui) runUnifiedChanges(action string, selected []string) {
	a := u.app
	a.work(func() {
		v := &u.patches
		question := "Apply the required compatibility patch and the selected optional features to this idle printer?"
		confirm := "Install patches"
		if action == "restore" {
			question = "Restore the selected printer patches from the verified backups?"
			confirm = "Restore selected"
			if len(selected) == 1 && selected[0] == "compat" {
				question = "Restore the compatibility patch? The installer will preserve compressed uploads if they are installed."
			}
		}
		if action == "screen-only" {
			question = "Install only the touchscreen ACE labels on this idle printer? You can restart separately to activate them."
			confirm = "Install labels only"
		}
		if !u.ask(question, confirm, "Cancel") {
			return
		}
		var progress *patchProgress
		u.gui(func() { u.beginPatchProgress(action, selected); progress = v.progress })
		report, err := a.unifiedRunProgress(action, selected, func(message string) {
			u.gui(func() {
				if v.progress == progress {
					v.progress.message = message
					v.working.Redraw()
				}
			})
		})
		u.logUnifiedReport(report, err)
		u.gui(func() {
			clear(v.selected)
			u.showUnifiedResult(report, err)
		})
	})
}

func screenRestartPending(report UnifiedReport) bool {
	state := report.Features["screen"].State
	return state == "pending-install" || state == "pending-restore"
}

func (u *ui) showUnifiedResult(report UnifiedReport, err error) {
	v := &u.patches
	v.progress = nil
	v.working.Hide()
	if report.Version != "" {
		v.report = report
	} else if err == nil {
		report = v.report
	}
	v.statusErr = err
	v.resultIdentity.SetLabel(v.targetIdentity(u.app.ip))
	v.resultTitle.SetLabel("Printer patch status")
	v.resultMessage.show(toneInfo, "If the printer is restarting, wait for it to finish, then click Check status again. Installed patches should show Active or Files verified.")
	v.resultNotice.SetLabel("")
	if err != nil {
		v.resultTitle.SetLabel("Some patches need attention")
		v.resultMessage.show(toneStop, "The update or status check did not finish. Open Show details. If the printer is restarting, wait for it to finish, then click Check status again.")
	} else if report.Reboot {
		v.resultTitle.SetLabel("Printer patches staged")
		v.resultMessage.show(toneInfo, "Wait for the printer to finish restarting, then click Check status again. Installed patches should show Active or Files verified.")
	}
	for i, spec := range patchSpecs {
		f := report.Features[spec.id]
		status := displayPatchState(f.State)
		if f.State == "installed" && spec.id == "speed" {
			status = "Files verified"
		}
		if f.State == "installed" && (spec.id == "compat" || spec.id == "gzip") {
			status = "Active"
		}
		if f.State == "installed" && spec.id == "screen" {
			status = "Files verified"
			v.resultNotice.SetLabel("Check the touchscreen to confirm that the ACE labels are visible.")
		}
		v.resultStates[i].SetLabel(status)
	}
	if err != nil {
		v.reboot.Hide()
		v.done.Show()
	} else if screenRestartPending(report) {
		v.resultNotice.SetLabel("When the printer is idle, restart it from the touchscreen. After verification, check the ACE labels on the touchscreen.")
		v.reboot.Hide()
		v.done.Show()
	} else if v.report.Reboot {
		if !v.report.Idle {
			v.resultNotice.SetLabel("Wait for the printer to become idle, then check its status again.")
		}
		v.reboot.Show()
		v.done.Hide()
	} else {
		v.reboot.Hide()
		v.done.Show()
	}
	u.show(pageResults)
}

func (u *ui) logUnifiedReport(report UnifiedReport, err error) {
	if err != nil {
		u.logf("Printer patch check: %s", oneLine(err.Error()))
	}
	if report.IdleDetail != "" {
		u.logf("Printer idle check: %s", oneLine(report.IdleDetail))
	}
	for _, step := range report.Steps {
		u.logf("%s", oneLine(step))
	}
	for _, spec := range patchSpecs {
		if f, ok := report.Features[spec.id]; ok && f.Detail != "" {
			u.logf("%s (%s): %s", spec.name, f.State, oneLine(f.Detail))
		}
	}
}

func (u *ui) verifyUnified(reboot bool) {
	a := u.app
	pw := u.pwIn.Value()
	a.work(func() {
		v := &u.patches
		if reboot {
			if screenRestartPending(v.report) {
				return
			}
			if !u.ask("Restart this idle printer to activate the staged changes and verify them?", "Reboot and verify", "Cancel") {
				return
			}
			u.gui(func() {
				v.resultTitle.SetLabel("Verifying printer patches")
				v.resultMessage.show(toneInfo, "Waiting for the printer to restart and reconnect…")
			})
			if err := a.unifiedReboot(); err != nil {
				u.logf("Reboot refused or failed: %s", oneLine(err.Error()))
				u.gui(func() { u.showUnifiedResult(UnifiedReport{}, err) })
				return
			}
			a.p.close()
			// A rebooting U1 can keep answering on its old SSH channel briefly.
			// Wait for SSH to go down before trusting a post-reboot response.
			deadline := time.Now().Add(25 * time.Second)
			for time.Now().Before(deadline) && sshAlive(a.ip, time.Second) {
				time.Sleep(time.Second)
			}
			deadline = time.Now().Add(time.Duration(a.waitSeconds) * time.Second)
			for time.Now().Before(deadline) && !sshAlive(a.ip, 2*time.Second) {
				time.Sleep(2 * time.Second)
			}
		}
		if err := a.p.connect(a.ip, pw, u.ask, reboot); err != nil {
			u.logf("Could not reconnect to verify patches: %s", oneLine(err.Error()))
			u.gui(func() { u.showUnifiedResult(UnifiedReport{}, err) })
			return
		}
		report, err := a.unifiedStatus()
		u.logUnifiedReport(report, err)
		u.gui(func() { u.showUnifiedResult(report, err) })
	})
}
