package main

import (
	"bufio"
	"bytes"
	_ "embed"
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"golang.org/x/crypto/ssh"
	"io"
	"strings"
	"time"
)

//go:embed payload/firmware-stage.py
var firmwareStageBody string

//go:embed payload/firmware-heaters.py
var firmwareHeaters string

var firmwareStage = []byte(firmwareHeaters + "\n" + firmwareStageBody)

// Keep the exec below Dropbear's command limit and read only the framed prefix.
// Remaining stdin belongs to the image stream or to the lease protocol.
const stageBootstrap = `/usr/bin/python3 -IB -c 'import os,sys,json,struct
def take(n):
    b=bytearray()
    while len(b)<n:
        chunk=os.read(0,n-len(b))
        if not chunk: raise EOFError("incomplete frame")
        b.extend(chunk)
    return bytes(b)
p,s=struct.unpack(">II",take(8))
if not 0<p<=262144 or not 0<s<=4096: raise ValueError("invalid firmware frame")
g={"__name__":"snorca_stage"}
exec(compile(take(p),"<snorca-firmware>","exec"),g)
snapshot=json.loads(take(s))
g[sys.argv[1]](snapshot)' `

type firmwareFrame struct {
	command string
	prefix  []byte
}

func firmwareStageCommand(s firmwareSnapshot, entry string) (firmwareFrame, error) {
	var frame firmwareFrame
	switch entry {
	case "run_stage", "preflight", "preparation_lease", "preflight_restore", "preparation_restore", "guarded_managed_restore":
	default:
		return frame, errors.New("Unknown printer transaction operation")
	}
	snapshot, err := json.Marshal(s)
	if err != nil {
		return frame, err
	}
	program := append(append([]byte{}, firmwareProbe...), firmwareStage...)
	if entry == "guarded_managed_restore" {
		code, e := json.Marshal(managedRestoreCode + "\n" + migrationCode)
		if e != nil {
			return frame, e
		}
		manifest, e := json.Marshal(string(managedRestoreProfile))
		if e != nil {
			return frame, e
		}
		program = append(program, []byte("\nmanaged_adapter={\"__name__\":\"snorca_managed\"}\nexec("+string(code)+",managed_adapter)\nrestore_manifest=json.loads("+string(manifest)+")\n")...)
	}
	if len(program) > 262144 || len(snapshot) > 4096 {
		return frame, errors.New("Firmware bootstrap frame exceeds printer limits")
	}
	frame.command = stageBootstrap + entry
	frame.prefix = make([]byte, 8, 8+len(program)+len(snapshot))
	binary.BigEndian.PutUint32(frame.prefix[:4], uint32(len(program)))
	binary.BigEndian.PutUint32(frame.prefix[4:8], uint32(len(snapshot)))
	frame.prefix = append(frame.prefix, program...)
	frame.prefix = append(frame.prefix, snapshot...)
	return frame, nil
}
func (a *app) guardedManagedRestore(s firmwareSnapshot) (string, error) {
	frame, err := firmwareStageCommand(s, "guarded_managed_restore")
	if err != nil {
		return "", err
	}
	out, code, err := a.p.run(frame.command, frame.prefix, 6*time.Minute)
	if strings.TrimSpace(out) == "snorca-reboot-requested" {
		return "reboot", nil
	}
	if err != nil {
		return "", err
	}
	if code != 0 {
		return "", fmt.Errorf("Guarded managed restore stopped: %s", shortErr(errors.New(oneLine(out))))
	}
	return "", errors.New("The managed restore did not confirm a reboot")
}

func (a *app) checkFirmwareTransferGuard(before firmwareSnapshot) error {
	entry, err := a.sourceGateEntry(before, "preflight")
	if err != nil {
		return err
	}
	command, err := firmwareStageCommand(before, entry)
	if err != nil {
		return err
	}
	out, code, err := a.p.run(command.command, command.prefix, 90*time.Second)
	if err != nil {
		return err
	}
	if code != 0 {
		return fmt.Errorf("Printer upgrade checks failed. %s", shortErr(errors.New(oneLine(out))))
	}
	return nil
}

// The source manifest and program are data encoded for a fixed command.
// The image streams over the authenticated channel directly into an exclusively created file.
func (a *app) sendStagedFirmware(image io.Reader, preflash firmwareSnapshot, attemptID string) error {
	a.p.mu.Lock()
	client, ip := a.p.client, a.p.ip
	a.p.mu.Unlock()
	if client == nil || ip != a.ip {
		return errNotConnected
	}
	preflash.DispatchProof = dispatchProof(preflash, attemptID)
	command, err := firmwareStageCommand(preflash, "run_stage")
	if err != nil {
		return err
	}
	session, err := client.NewSession()
	if err != nil {
		return err
	}
	defer session.Close()
	var output stageOutput
	session.Stdout = &output
	session.Stdin = io.MultiReader(bytes.NewReader(command.prefix), image)
	timer := time.AfterFunc(17*time.Minute, func() { session.Close() })
	defer timer.Stop()
	err = session.Run(command.command)
	var result struct{ Result, Reason string }
	if !output.overflow && json.Unmarshal(output.body.Bytes(), &result) == nil && result.Result == "aborted-before-dispatch" {
		return &stageRejected{reason: result.Reason}
	}
	if err != nil {
		return errors.New("Printer staging or dispatch was interrupted. Verify the printer and saved attempt receipt before continuing.")
	}
	return nil
}

type stageRejected struct{ reason string }

func (e *stageRejected) Error() string {
	return "The printer canceled staging before dispatch: " + e.reason
}

type stageOutput struct {
	body     bytes.Buffer
	overflow bool
}

func (o *stageOutput) Write(p []byte) (int, error) {
	if o.body.Len()+len(p) > 1024 {
		o.overflow = true
		return len(p), nil
	}
	return o.body.Write(p)
}

type firmwarePreparationLease struct {
	session *ssh.Session
	input   io.WriteCloser
	reply   *bufio.Reader
	timer   *time.Timer
}

func (l *firmwarePreparationLease) close() { l.timer.Stop(); l.input.Close(); l.session.Close() }
func (a *app) acquirePreparationLease(s firmwareSnapshot, entry string) (*firmwarePreparationLease, error) {
	command, err := firmwareStageCommand(s, entry)
	if err != nil {
		return nil, err
	}
	a.p.mu.Lock()
	client := a.p.client
	ip := a.p.ip
	a.p.mu.Unlock()
	if client == nil || ip != a.ip {
		return nil, errNotConnected
	}
	session, err := client.NewSession()
	if err != nil {
		return nil, err
	}
	input, err := session.StdinPipe()
	if err != nil {
		session.Close()
		return nil, err
	}
	stdout, err := session.StdoutPipe()
	if err != nil {
		session.Close()
		return nil, err
	}
	l := &firmwarePreparationLease{session, input, bufio.NewReader(io.LimitReader(stdout, 128)), time.AfterFunc(90*time.Second, func() { session.Close() })}
	if err = session.Start(command.command); err != nil {
		l.close()
		return nil, err
	}
	if _, err = l.input.Write(command.prefix); err != nil {
		l.close()
		return nil, err
	}
	if line, err := l.reply.ReadString('\n'); err != nil || line != "RESERVED\n" {
		l.close()
		return nil, errors.New("Could not verify the printer's exclusive preparation reservation")
	}
	l.timer.Reset(6 * time.Minute)
	return l, nil
}
func (l *firmwarePreparationLease) finish(reboot bool) error {
	defer l.close()
	request, expect := "release\n", "RELEASED\n"
	if reboot {
		request, expect = "reboot\n", "HELD\n"
	}
	if _, err := io.WriteString(l.input, request); err != nil && !reboot {
		return err
	}
	line, err := l.reply.ReadString('\n')
	if reboot && err != nil {
		return nil
	}
	if err != nil || line != expect {
		return errors.New("Could not verify release of the printer preparation reservation")
	}
	return nil
}

func (a *app) sourceGateEntry(s firmwareSnapshot, stock string) (string, error) {
	if s.Managed && s.Build == migrationOrigin {
		state, err := a.migrationAction(s, "inspect")
		if err != nil {
			return "", err
		}
		if state == "restore" {
			if stock == "preflight" {
				return "preflight_restore", nil
			}
			return "preparation_restore", nil
		}
	}
	return stock, nil
}
