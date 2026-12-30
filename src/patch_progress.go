package main

import (
	"bytes"
	"fmt"
	"strings"
	"time"

	"github.com/pwiecz/go-fltk"
)

// The remote helper reports a phase only when it enters that operation. Its
// final JSON stays on stdout, separate from this line-framed stderr protocol.
const phasePrefix = "snorca-patch-phase:"

var phaseText = map[string]string{
	"checking": "Checking printer readiness",
	"backup":   "Saving or checking backups",
	"compat":   "Updating slicer compatibility",
	"gzip":     "Updating compressed uploads",
	"speed":    "Updating direct-feed preparation",
	"screen":   "Updating touchscreen labels",
	"verify":   "Verifying printer patches",
}

type phaseWriter struct {
	pending []byte
	discard bool
	notify  func(string)
}

func (w *phaseWriter) Write(p []byte) (int, error) {
	total := len(p)
	for len(p) > 0 {
		end := bytes.IndexByte(p, '\n')
		part := p
		if end >= 0 {
			part = p[:end]
		}
		if !w.discard && len(w.pending)+len(part) <= 64 {
			w.pending = append(w.pending, part...)
		} else {
			w.discard = true
		}
		if end < 0 {
			break
		}
		if !w.discard {
			name, ok := strings.CutPrefix(string(w.pending), phasePrefix)
			if text, known := phaseText[name]; ok && known {
				w.notify(text)
			}
		}
		w.pending = w.pending[:0]
		w.discard = false
		p = p[end+1:]
	}
	return total, nil
}

type patchProgress struct {
	started time.Time
	message string
}

func (u *ui) beginPatchProgress(action string, selected []string) {
	v := &u.patches
	p := &patchProgress{started: time.Now(), message: "Waiting for printer"}
	v.progress = p
	v.resultTitle.SetLabel("Updating printer patches")
	v.resultIdentity.SetLabel(v.targetIdentity(u.app.ip))
	v.resultMessage.hide()
	v.working.Show()
	v.resultNotice.SetLabel("Keep this window open until the update finishes.")
	chosen := map[string]bool{"compat": action == "install", "screen": action == "screen-only"}
	for _, id := range selected {
		chosen[id] = true
	}
	for i, spec := range patchSpecs {
		v.resultStates[i].SetLabel("")
		if chosen[spec.id] {
			v.resultStates[i].SetLabel("Selected")
		}
	}
	v.reboot.Hide()
	v.done.Show()
	u.show(pageResults)
	u.refreshUnifiedControls()
	var tick func()
	tick = func() {
		if v.progress != p {
			return
		}
		v.working.Redraw()
		fltk.RepeatTimeout(.10, tick)
	}
	fltk.AddTimeout(.10, tick)
}

func (v *unifiedUI) drawPatchProgress() {
	p := v.progress
	if p == nil {
		return
	}
	b := v.working
	x, y, w, h := b.X(), b.Y(), b.W(), b.H()
	elapsed := time.Since(p.started)
	drawRounded(x, y, w, h, 9, fltk.Color(0xd6e3f400))
	drawRounded(x+1, y+1, w-2, h-2, 8, fltk.Color(0xf1f6fd00))
	// A single moving segment shows activity, independent of bytes or steps.
	left, width := x+16, w-32
	drawRounded(left, y+h-19, width, 4, 2, fltk.Color(0xd1deef00))
	segment := width / 5
	cycle := int(elapsed/(10*time.Millisecond)) % 240
	if cycle > 120 {
		cycle = 240 - cycle
	}
	drawRounded(left+(width-segment)*cycle/120, y+h-19, segment, 4, 2, colBlue)
	fltk.SetDrawColor(colText)
	fltk.SetDrawFont(fltk.HELVETICA_BOLD, 16)
	fltk.Draw(p.message, left, y+14, width-140, 27, fltk.ALIGN_LEFT|fltk.ALIGN_INSIDE)
	secs := int(elapsed / time.Second)
	fltk.SetDrawColor(colGrey)
	fltk.SetDrawFont(fltk.HELVETICA, 13)
	fltk.Draw(fmt.Sprintf("Elapsed  %d:%02d", secs/60, secs%60), left+width-140, y+15, 140, 24, fltk.ALIGN_RIGHT|fltk.ALIGN_INSIDE)
}
