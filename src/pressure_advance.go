package main

import _ "embed"

//go:embed payload/pressure-advance.py
var pressureScript string

//go:embed payload/multiace-pressure-advance-1.97.patch
var pressurePatch197 string

//go:embed payload/multiace-pressure-advance-2.00.patch
var pressurePatch200 string

//go:embed payload/multiace-pressure-advance-2.00-ace.patch
var pressurePatch200ACE string

//go:embed payload/multiace-pressure-advance-1.97-ace.patch
var pressurePatch197ACE string

//go:embed payload/multiace-pressure-advance-1.97-rc1.patch
var pressurePatch197RC1 string

//go:embed payload/multiace-pressure-advance-1.97-ace-rc1.patch
var pressurePatch197ACERC1 string

//go:embed payload/multiace-direct-feed-1.97.patch
var speedPatch197 string

//go:embed payload/multiace-direct-feed-2.00.patch
var speedPatch200 string

//go:embed payload/multiace-direct-feed-2.00-previous.patch
var speedPatch200Previous string

//go:embed payload/direct-feed-release.json
var speedHashes string
