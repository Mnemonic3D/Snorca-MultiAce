package main

import (
	"reflect"
	"strings"
	"testing"
)

func TestPatchPhaseFrames(t *testing.T) {
	var got []string
	w := phaseWriter{notify: func(s string) { got = append(got, s) }}
	for _, part := range []string{"snorca-patch-ph", "ase:checking\nlog chatter\nsnorca-patch-phase:bogus\n", strings.Repeat("a", 4000), "snorca-patch-phase:compat\nsnorca-patch-phase:backup\nsnorca-patch-phase:verify\n"} {
		n, err := w.Write([]byte(part))
		if n != len(part) || err != nil {
			t.Fatal(n, err)
		}
	}
	if want := []string{phaseText["checking"], phaseText["backup"], phaseText["verify"]}; !reflect.DeepEqual(want, got) {
		t.Fatalf("phases: %v", got)
	}
}
