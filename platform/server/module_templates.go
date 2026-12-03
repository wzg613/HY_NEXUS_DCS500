package server

import (
	"encoding/json"
	"fmt"
	"strings"
)

var moduleTemplates = map[string]map[string]string{
	"CPU":  {"ip": "string", "rack": "int"},
	"DI16": {"range": "string", "filterMs": "int"},
	"DO16": {"range": "string", "maxCurrent": "int"},
	"AI8":  {"range": "string", "unit": "string"},
	"AO8":  {"range": "string", "unit": "string"},
	"COMM": {"baud": "int", "parity": "string"},
}

func ValidateModuleParams(typ, params string) error {
	t := strings.ToUpper(strings.TrimSpace(typ))
	spec, ok := moduleTemplates[t]
	if !ok {
		return nil
	}
	if strings.TrimSpace(params) == "" {
		params = "{}"
	}
	var m map[string]any
	if err := json.Unmarshal([]byte(params), &m); err != nil {
		return fmt.Errorf("参数不是合法 JSON")
	}
	for k, v := range m {
		want, known := spec[k]
		if !known {
			return fmt.Errorf("模块 %s 不支持参数 %s", t, k)
		}
		switch want {
		case "int":
			if _, ok := v.(float64); !ok {
				return fmt.Errorf("参数 %s 应为整数", k)
			}
		case "string":
			if _, ok := v.(string); !ok {
				return fmt.Errorf("参数 %s 应为字符串", k)
			}
		}
	}
	return nil
}
