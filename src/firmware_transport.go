package main

import (
	"context"
	"errors"
	"net"
	"net/http"
)

type firmwareSnapshot struct {
	Serial, Build, Profile, MultiACE, BootID, Slot, HostKey string
	DispatchProof                                           string `json:",omitempty"`
	Managed                                                 bool
}

func (s firmwareSnapshot) target() bool {
	return s.Build == "rolling-1721d0f" && s.Profile == "extended-decay71" && s.MultiACE == "2.01+6f11b089" && !s.Managed
}
func (s firmwareSnapshot) samePrinter(o firmwareSnapshot) bool {
	return s.Serial != "" && s.Serial == o.Serial && s.HostKey != "" && s.HostKey == o.HostKey
}
func (a *app) firmwareClient() (*http.Client, error) {
	a.p.mu.Lock()
	c := a.p.client
	ip := a.p.ip
	a.p.mu.Unlock()
	if c == nil || ip != a.ip {
		return nil, errNotConnected
	}
	tr := &http.Transport{DisableKeepAlives: true, DialContext: func(ctx context.Context, network, addr string) (net.Conn, error) {
		if network != "tcp" || addr != "127.0.0.1:80" {
			return nil, errors.New("Unexpected firmware service address.")
		}
		return c.DialContext(ctx, "tcp", addr)
	}}
	return &http.Client{Transport: tr, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}, nil
}
