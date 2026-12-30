package main

import (
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"strings"
	"time"
)

//go:embed payload/unified.py
var unifiedScript []byte

//go:embed payload/receiver-update.py
var receiverScript string

//go:embed payload/receiver-variants.json
var receiverVariants json.RawMessage

//go:embed payload/job-guard-variants.json
var jobGuardVariants json.RawMessage

//go:embed payload/firmware-platforms.json
var firmwarePlatforms json.RawMessage

type UnifiedFeature struct {
	State, Detail string
}

type UnifiedReport struct {
	Version, Firmware, Error                   string
	IdleDetail                                 string
	Idle, Persistent, Reboot, ScreenOnlyTarget bool
	Features                                   map[string]UnifiedFeature
	Steps                                      []string
}

type unifiedRequest struct {
	Progress                                          bool
	Action                                            string
	Selected                                          []string
	PressureScript, ReceiverScript, HeaterScript      string
	Pressure, Speed                                   map[string]string
	Receiver, JobGuard, Platforms                     json.RawMessage
	ScreenLib, ScreenLib212, ScreenLib220, ScreenHook []byte
}

func (a *app) unifiedRun(action string, selected []string) (UnifiedReport, error) {
	return a.unifiedRunProgress(action, selected, nil)
}

func (a *app) unifiedRunProgress(action string, selected []string, notify func(string)) (UnifiedReport, error) {
	var report UnifiedReport
	if ok, reason := payloadOK(); !ok {
		return report, errors.New(reason)
	}
	request := unifiedRequest{
		Action: action, Selected: selected, Progress: notify != nil,
		PressureScript: pressureScript, ReceiverScript: receiverScript, HeaterScript: firmwareHeaters,
		Pressure: map[string]string{"1.97": pressurePatch197, "2.00": pressurePatch200, "1.97-ace": pressurePatch197ACE, "2.00-ace": pressurePatch200ACE, "1.97-rc1": pressurePatch197RC1, "1.97-ace-rc1": pressurePatch197ACERC1},
		Speed:    map[string]string{"1.97": speedPatch197, "2.00": speedPatch200, "2.00-previous": speedPatch200Previous, "hashes": speedHashes},
		Receiver: receiverVariants, JobGuard: jobGuardVariants, Platforms: firmwarePlatforms, ScreenLib: libFile, ScreenLib212: libFile212, ScreenLib220: libFile220, ScreenHook: hookFile,
	}
	payload, err := json.Marshal(request)
	if err != nil {
		return report, err
	}
	cmd := fmt.Sprintf("/usr/bin/python3 -B -c 'import sys; exec(compile(sys.stdin.buffer.read(%d), \"<snorca-unified>\", \"exec\"))'", len(unifiedScript))
	input := make([]byte, 0, len(unifiedScript)+len(payload))
	input = append(input, unifiedScript...)
	input = append(input, payload...)
	var phases io.Writer
	if notify != nil {
		phases = &phaseWriter{notify: notify}
	}
	out, code, err := a.p.runWithStderr(cmd, input, 240*time.Second, phases)
	// Only a preflight-checked, immediately impending reboot emits this marker.
	if rest, ok := strings.CutPrefix(out, "snorca-reboot-requested\n"); action == "reboot" && ok {
		out = rest
		if err != nil && strings.TrimSpace(out) == "" {
			return report, nil // The reconnect and status check verify the outcome.
		}
	}
	if err != nil {
		return report, fmt.Errorf("Printer connection interrupted. Reconnect and check each patch: %w", err)
	}
	if err := json.Unmarshal([]byte(out), &report); err != nil {
		return report, fmt.Errorf("Could not read the printer's patch report (exit %d). Reconnect and check each patch.", code)
	}
	if report.Error != "" {
		return report, errors.New(report.Error)
	}
	if code != 0 || report.Features == nil {
		return report, errors.New("Incomplete printer patch report. Reconnect and check each patch.")
	}
	return report, nil
}

func (a *app) unifiedStatus() (UnifiedReport, error) {
	return a.unifiedRun("status", nil)
}

func (a *app) unifiedApply(restore bool, selected []string) (UnifiedReport, error) {
	action := "install"
	if restore {
		action = "restore"
	}
	return a.unifiedRun(action, selected)
}

func (a *app) unifiedReboot() error {
	_, err := a.unifiedRun("reboot", nil)
	return err
}
