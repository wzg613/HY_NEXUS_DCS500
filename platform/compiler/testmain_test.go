package compiler

import (
	"os"
	"testing"
)

func TestMain(m *testing.M) {
	_ = os.Setenv("NEXUS_NSC_VAR_META", "1")
	os.Exit(m.Run())
}
