package main

import (
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"time"
)

//go:embed payload/firmware-probe.py
var firmwareProbeBody string

//go:embed payload/firmware-slot.py
var firmwareSlotCode string

var firmwareProbe = []byte(firmwareSlotCode + "\n" + firmwareProbeBody)

func (a *app) firmwareRead() (firmwareSnapshot, error) {
	var s firmwareSnapshot
	out, code, err := a.p.run("/usr/bin/python3 -IB -", firmwareProbe, 45*time.Second)
	if err != nil {
		return s, err
	}
	if code != 0 {
		return s, fmt.Errorf("Printer check: %s", oneLine(out))
	}
	var wire struct {
		firmwareSnapshot
		ReportedSlot string
	}
	err = json.Unmarshal([]byte(out), &wire)
	s = wire.firmwareSnapshot
	if err != nil || s.Serial == "" || s.Slot == "" || s.BootID == "" {
		return s, errors.New("Incomplete firmware status.")
	}
	s.HostKey = a.p.accepted[a.ip]
	if s.HostKey == "" {
		return s, errors.New("Printer SSH identity not verified.")
	}
	if wire.ReportedSlot != "" && wire.ReportedSlot != s.Slot {
		a.p.logf("Running system slot %s confirmed by kernel and mounted partition. Firmware Config displays %s.", s.Slot, wire.ReportedSlot)
	}
	return s, nil
}
