package main

import (
	"flag"
	"os"
	"runtime"
	"strings"

	"github.com/pwiecz/go-fltk"
)

const title = "RC2 Hotfix #2-r1 - Login Fix"
const (
	winW = 684
	winH = 430
	padX = 24
	navY = 372
)

func init() { runtime.LockOSThread() }

type installer struct {
	win                         *fltk.Window
	target                      *fltk.Input
	browse, apply, cancel       *fltk.Button
	status                      *panel
	confirming, busy, installed bool
}

func (v *installer) refresh() {
	if v.busy {
		v.target.Deactivate()
		v.browse.Deactivate()
		v.apply.Deactivate()
		v.cancel.Deactivate()
		return
	}
	v.cancel.Activate()
	if v.confirming {
		v.target.Deactivate()
		v.browse.Deactivate()
		v.apply.SetLabel("Confirm install")
		v.cancel.SetLabel("Back")
		v.apply.Activate()
		return
	}
	v.target.Activate()
	v.browse.Activate()
	v.apply.SetLabel("Install Login Fix")
	v.cancel.SetLabel("Close")
	if strings.TrimSpace(v.target.Value()) == "" || v.installed {
		v.apply.Deactivate()
	} else {
		v.apply.Activate()
	}
}
func (v *installer) choose() {
	c := fltk.NewNativeFileChooser()
	defer c.Destroy()
	if runtime.GOOS == "windows" {
		c.SetType(fltk.NativeFileChooser_BROWSE_DIRECTORY)
		c.SetTitle("Choose the RC2 folder containing SnorcaMultiAce.exe")
	} else {
		c.SetType(fltk.NativeFileChooser_BROWSE_FILE)
		c.SetTitle("Choose the original RC2 AppImage")
		c.SetFilter("RC2 AppImage\t*.AppImage")
	}
	if c.Show() == 0 && len(c.Filenames()) == 1 {
		v.target.SetValue(c.Filenames()[0])
		v.installed = false
		v.refresh()
	}
}
func (v *installer) install() {
	if v.busy {
		return
	}
	target := strings.TrimSpace(v.target.Value())
	if target == "" {
		return
	}
	if !v.confirming {
		v.confirming = true
		msg := "Apply the Login Fix to the selected RC2 installation? No printer connection or firmware changes."
		if runtime.GOOS == "windows" {
			msg = "Apply Login Fix? Older web files will be kept in a backup. No printer or firmware changes. Windows may ask for administrator permission."
		}
		v.status.show(toneInfo, msg)
		v.refresh()
		return
	}
	v.confirming = false
	v.busy = true
	v.status.show(toneInfo, "Verifying RC2 and applying the Login Fix…")
	v.refresh()
	go func() {
		msg, err := slicerLoginRun(target)
		fltk.Awake(func() {
			v.busy = false
			if err != nil {
				v.status.show(toneStop, err.Error())
			} else {
				v.installed = true
				v.status.show(toneOK, msg)
			}
			v.refresh()
		})
	}()
}
func (v *installer) back() {
	if v.busy {
		return
	}
	if v.confirming {
		v.confirming = false
		v.status.show(toneInfo, "Close Snorca Multi-Ace before installing. Your original files are backed up and verified.")
		v.refresh()
		return
	}
	v.win.Hide()
}
func newInstaller() *installer {
	v := &installer{}
	if sx, sy, sw, sh := fltk.ScreenWorkArea(0); sw > 0 {
		x := sx + (sw-winW)/2
		y := sy + (sh-winH)/3
		v.win = fltk.NewWindowWithPosition(x, y, winW, winH, title)
	} else {
		v.win = fltk.NewWindow(winW, winH, title)
	}
	v.win.SetColor(colWhite)
	h := fltk.NewBox(themeRounded, 8, 6, winW-16, 47, "  RC2 Hotfix #2-r1")
	h.SetColor(colHeader)
	h.SetLabelColor(colText)
	h.SetLabelFont(fltk.HELVETICA_BOLD)
	h.SetLabelSize(17)
	h.SetAlign(fltk.ALIGN_INSIDE | fltk.ALIGN_LEFT)
	label(padX, 76, winW-2*padX, 40, "Login Fix", 25, colText).SetLabelFont(fltk.HELVETICA_BOLD)
	label(padX, 120, winW-2*padX, 48, "Restores the Snapmaker Login/Register screen in Snorca Multi-Ace 19 RC2. No printer or firmware changes.", 14, colGrey)
	targetLabel := "Original RC2 AppImage"
	if runtime.GOOS == "windows" {
		targetLabel = "Existing RC2 program folder"
	}
	label(padX, 176, 420, 23, targetLabel, 14, colText).SetLabelFont(fltk.HELVETICA_BOLD)
	v.target = fltk.NewInput(padX, 204, winW-2*padX-120, 42)
	v.target.SetBox(themeInputBox)
	v.target.SetColor(colWhite)
	v.target.SetValue(slicerLoginDefaultTarget())
	v.target.SetCallbackCondition(fltk.WhenChanged)
	v.target.SetCallback(func() { v.installed = false; v.refresh() })
	v.browse = button(winW-padX-108, 206, 108, "Browse…", false)
	v.browse.SetCallback(v.choose)
	v.status = newPanel(padX, 257, winW-2*padX, 91)
	v.status.show(toneInfo, "Close Snorca Multi-Ace before installing. Your original files are backed up and verified.")
	divider := fltk.NewBox(fltk.FLAT_BOX, padX, 359, winW-2*padX, 1)
	divider.SetColor(fltk.Color(0xd9e1ec00))
	v.cancel = button(padX, navY, 100, "Close", false)
	v.cancel.SetCallback(v.back)
	v.apply = button(winW-padX-190, navY, 190, "Install Login Fix", true)
	v.apply.SetCallback(v.install)
	v.win.End()
	v.win.SetCallback(v.back)
	v.refresh()
	return v
}
func main() {
	localLogin := flag.String("apply-local-login", "", "Apply the verified local RC2 patch (Windows administrator child)")
	flag.Parse()
	if *localLogin != "" {
		os.Exit(runLocalLoginChild(*localLogin))
	}
	noPrefsFiles()
	fltk.Lock()
	fltk.SetScheme("gtk+")
	installThemeBoxes()
	fltk.SetBackgroundColor(255, 255, 255)
	fltk.SetBackground2Color(255, 255, 255)
	fltk.SetForegroundColor(0x11, 0x11, 0x11)
	for i := 0; i < fltk.ScreenCount(); i++ {
		_, _, _, h := fltk.ScreenWorkArea(i)
		if h > 0 && h < winH+50 {
			scale := fltk.ScreenScale(i) * float32(h) / float32(winH+50)
			if scale < .6 {
				scale = .6
			}
			fltk.SetScreenScale(i, scale)
		}
	}
	v := newInstaller()
	v.win.Show()
	fltk.Run()
}
