package main

import "github.com/pwiecz/go-fltk"

const (
	themeRounded  = fltk.FREE_BOXTYPE
	themeInputBox = themeRounded + 1
)

var (
	colBlue     = fltk.Color(0x0c63e200)
	colLight    = fltk.Color(0xf6f8fb00)
	colHeader   = fltk.Color(0xf6f8fb00)
	colText     = fltk.Color(0x202b3d00)
	colBody     = fltk.Color(0x34435a00)
	colGrey     = fltk.Color(0x4c5b7100)
	colGreen    = fltk.Color(0x0c63e200)
	colGreenTxt = fltk.Color(0x154f9e00)
	colGreenBg  = fltk.Color(0xedf4ff00)
	colOrange   = fltk.Color(0xe3740000)
	colOrangeTx = fltk.Color(0x7a410000)
	colOrangeBg = fltk.Color(0xfff4e500)
	colDot      = fltk.Color(0x9aa0a600) // neutral grey: "not done yet" or a plain fact, never a warning
	colRed      = fltk.Color(0xc5221f00)
	colRedTxt   = fltk.Color(0xa50e0e00)
	colRedBg    = fltk.Color(0xfce8e600)
	colWhite    = fltk.Color(0xffffff00)
)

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

func label(x, y, w, h int, text string, size int, col fltk.Color) *fltk.Box {
	b := fltk.NewBox(fltk.NO_BOX, x, y, w, h, text)
	b.SetAlign(fltk.ALIGN_INSIDE | fltk.ALIGN_LEFT | fltk.ALIGN_TOP | fltk.ALIGN_WRAP)
	b.SetLabelSize(size)
	b.SetLabelColor(col)
	return b
}

func button(x, y, w int, text string, primary bool) *fltk.Button {
	b := fltk.NewButton(x, y, w, 38, text)
	b.SetLabelFont(fltk.HELVETICA_BOLD)
	b.SetLabelSize(15)
	b.SetBox(themeRounded)
	b.SetDownBox(themeRounded)
	b.SetDrawHandler(func(func()) {
		bg, fg := fltk.Color(0xe9eef500), colText
		switch {
		case !b.IsActive():
			bg, fg = fltk.Color(0xe9eef500), colGrey
		case primary && b.Value():
			bg, fg = fltk.Color(0x1557b000), colWhite
		case primary:
			bg, fg = colBlue, colWhite
		case b.Value():
			bg = fltk.Color(0xd9e1ec00)
		}
		x, y, w, h := b.X(), b.Y(), b.W(), b.H()
		drawRounded(x, y, w, h, 8, bg)
		fltk.SetDrawColor(fg)
		fltk.SetDrawFont(b.LabelFont(), b.LabelSize())
		fltk.Draw(b.Label(), x+5, y, w-10, h, fltk.ALIGN_INSIDE|fltk.ALIGN_CENTER)
		if b.HasFocus() {
			fltk.DrawFocusRect(x+2, y+2, w-4, h-4)
		}
	})
	return b
}

// panel is a coloured message box (caution, success, stop).
type panel struct{ box *fltk.Box }

func newPanel(x, y, w, h int) *panel {
	b := fltk.NewBox(fltk.BORDER_BOX, x, y, w, h)
	b.SetAlign(fltk.ALIGN_INSIDE | fltk.ALIGN_LEFT | fltk.ALIGN_TOP | fltk.ALIGN_WRAP)
	b.SetLabelSize(15)
	b.Hide()
	return &panel{b}
}

type tone int

const (
	toneCaution tone = iota
	toneOK
	toneStop
	toneInfo
)

func (p *panel) show(t tone, text string) {
	bg, fg, border := colOrangeBg, colOrangeTx, colOrange
	switch t {
	case toneOK:
		bg, fg, border = colGreenBg, colGreenTxt, colGreen
	case toneStop:
		bg, fg, border = colRedBg, colRedTxt, colRed
	case toneInfo:
		bg, fg, border = fltk.Color(0xe8f0fe00), fltk.Color(0x174ea600), colBlue
	}
	p.box.SetColor(bg)
	p.box.SetLabelColor(fg)
	p.box.SetSelectionColor(border)
	p.box.SetDrawHandler(func(base func()) {
		X, Y, W, H := p.box.X(), p.box.Y(), p.box.W(), p.box.H()
		drawRounded(X, Y, W, H, 9, border)
		drawRounded(X+1, Y+1, W-2, H-2, 8, bg)
		fltk.SetDrawColor(fg)
		fltk.SetDrawFont(fltk.HELVETICA, 15)
		fltk.Draw(p.box.Label(), X+12, Y+10, W-24, H-20, fltk.ALIGN_INSIDE|fltk.ALIGN_LEFT|fltk.ALIGN_TOP|fltk.ALIGN_WRAP)
	})
	p.box.SetLabel(text)
	p.box.Show()
	p.box.Redraw()
}

func (p *panel) hide() { p.box.Hide(); redrawParent(p.box) }

func redrawParent(b *fltk.Box) {
	if pr := b.Parent(); pr != nil {
		pr.Redraw()
	}
}
