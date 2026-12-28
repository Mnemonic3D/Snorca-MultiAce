package main

import (
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"time"
)

//go:embed payload/firmware-probe.py
var firmwareProbe []byte

func (a *app) firmwareRead() (firmwareSnapshot, error) {
	var s firmwareSnapshot
	out, code, err := a.p.run("/usr/bin/python3 -IB -", firmwareProbe, 45*time.Second)
	if err != nil {
		return s, err
	}
	if code != 0 {
		return s, fmt.Errorf("Printer check: %s", oneLine(out))
	}
	err = json.Unmarshal([]byte(out), &s)
	if err != nil || s.Serial == "" || s.Slot == "" || s.BootID == "" {
		return s, errors.New("Incomplete firmware status.")
	}
	s.HostKey = a.p.accepted[a.ip]
	if s.HostKey == "" {
		return s, errors.New("Printer SSH identity not verified.")
	}
	return s, nil
}
