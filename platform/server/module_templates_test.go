package server

import "testing"

func TestModuleParamValidation(t *testing.T) {
	if err := ValidateModuleParams("DI16", `{"range":"24V","filterMs":10}`); err != nil {
		t.Fatal(err)
	}
	if err := ValidateModuleParams("DI16", `{"bogus":1}`); err == nil {
		t.Fatal("unknown param accepted")
	}
	if err := ValidateModuleParams("DI16", `{"filterMs":"x"}`); err == nil {
		t.Fatal("bad type accepted")
	}
	if err := ValidateModuleParams("CUSTOM", `{"anything":1}`); err != nil {
		t.Fatal(err)
	}
}
