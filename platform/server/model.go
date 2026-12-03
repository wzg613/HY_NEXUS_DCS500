package server

type Project struct {
	ID            string `json:"id"`
	Name          string `json:"name"`
	SchemaVersion int    `json:"schemaVersion"`
	CreatedAt     string `json:"createdAt"`
	OwnerID       string `json:"ownerId,omitempty"`
}

type Pou struct {
	ID            string `json:"id"`
	ProjectID     string `json:"projectId"`
	Name          string `json:"name"`
	Kind          string `json:"kind"`     // PROGRAM/FUNCTION_BLOCK/FUNCTION
	Language      string `json:"language"` // ST/FBD
	InterfaceJSON string `json:"interfaceJson"`
	Body          string `json:"body"`
	Checksum      string `json:"checksum"`
	InstanceOf    string `json:"instanceOf,omitempty"`
}

type Task struct {
	ID         string `json:"id"`
	ProjectID  string `json:"projectId"`
	Name       string `json:"name"`
	Kind       string `json:"kind"` // cyclic/event
	IntervalMs int    `json:"intervalMs"`
	Priority   int    `json:"priority"`
	ProgramID  string `json:"programId,omitempty"`
	Enabled    bool   `json:"enabled"`
}

type GlobalTag struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	Name      string `json:"name"`
	Type      string `json:"type"`
	Address   string `json:"address,omitempty"`
	Binding   string `json:"binding,omitempty"`
	Comment   string `json:"comment,omitempty"`
	ReadOnly  bool   `json:"readonly"`
	Retain    bool   `json:"retain"`
}

type Variable struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	PouID     string `json:"pouId,omitempty"`
	Name      string `json:"name"`
	Type      string `json:"type"`
	Scope     string `json:"scope"`
	Init      string `json:"init,omitempty"`
	Retain    bool   `json:"retain"`
	Constant  bool   `json:"constant"`
	Comment   string `json:"comment,omitempty"`
	Binding   string `json:"binding,omitempty"`
	Target    string `json:"target,omitempty"`
}

type Device struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	Name      string `json:"name"`
	Type      string `json:"type"`     // modbus-tcp / ethernet-ip / ...
	Protocol  string `json:"protocol"` // modbus-tcp
	Address   string `json:"address"`  // host:port
	Params    string `json:"params"`   // JSON
	ByteOrder string `json:"byteOrder"`
	WordOrder string `json:"wordOrder"`
}

type DevicePoint struct {
	ID        string  `json:"id"`
	DeviceID  string  `json:"deviceId"`
	Name      string  `json:"name"`
	Function  string  `json:"function"` // coil/discrete/holding/input
	Address   int     `json:"address"`
	Type      string  `json:"type"` // bool/int16/uint16/int32/uint32/float32
	Scale     float64 `json:"scale"`
	Unit      string  `json:"unit"`
	ByteOrder string  `json:"byteOrder"`
	WordOrder string  `json:"wordOrder"`
	ModuleID  string  `json:"moduleId,omitempty"`
}
