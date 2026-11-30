package main

// 工程站在线值：读取控制器 Modbus TCP 从站（48 点）。
// 控制器侧实现见 HY_DCS500 `src/ctrl/modbus_slave.cpp`：
//   线圈 0..15 = DI，16..31 = DO
//   FC4 0..15 = AI0..7（float32，2 寄存器/点）
//   FC3 0..15 = AO0..7（float32）

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"math"
	"net"
	"time"
)

type ctrlIoSnapshot struct {
	DI []bool    `json:"di"`
	DO []bool    `json:"do"`
	AI []float64 `json:"ai"`
	AO []float64 `json:"ao"`
	TS string    `json:"ts"`
}

type modbusTCPClient struct {
	conn net.Conn
	tid  uint16
}

func dialModbus(addr string, timeout time.Duration) (*modbusTCPClient, error) {
	conn, err := net.DialTimeout("tcp", addr, timeout)
	if err != nil {
		return nil, err
	}
	_ = conn.SetDeadline(time.Now().Add(timeout))
	return &modbusTCPClient{conn: conn}, nil
}

func (c *modbusTCPClient) close() { _ = c.conn.Close() }

func (c *modbusTCPClient) transact(pdu []byte) ([]byte, error) {
	c.tid++
	req := make([]byte, 7+len(pdu))
	binary.BigEndian.PutUint16(req[0:2], c.tid)
	binary.BigEndian.PutUint16(req[4:6], uint16(len(pdu)+1))
	req[6] = 1
	copy(req[7:], pdu)
	if _, err := c.conn.Write(req); err != nil {
		return nil, err
	}
	hdr := make([]byte, 7)
	if _, err := io.ReadFull(c.conn, hdr); err != nil {
		return nil, err
	}
	n := int(binary.BigEndian.Uint16(hdr[4:6])) - 1
	if n < 1 || n > 260 {
		return nil, errors.New("bad mbap length")
	}
	resp := make([]byte, n)
	if _, err := io.ReadFull(c.conn, resp); err != nil {
		return nil, err
	}
	if resp[0]&0x80 != 0 {
		return nil, fmt.Errorf("modbus exception %d", resp[1])
	}
	return resp, nil
}

func (c *modbusTCPClient) readCoils(start, qty uint16) ([]bool, error) {
	resp, err := c.transact([]byte{1, byte(start >> 8), byte(start), byte(qty >> 8), byte(qty)})
	if err != nil {
		return nil, err
	}
	bits := make([]bool, qty)
	for i := 0; i < int(qty); i++ {
		bits[i] = resp[2+i/8]&(1<<uint(i%8)) != 0
	}
	return bits, nil
}

func (c *modbusTCPClient) readRegs(fc byte, qty uint16) ([]uint16, error) {
	resp, err := c.transact([]byte{fc, 0, 0, byte(qty >> 8), byte(qty)})
	if err != nil {
		return nil, err
	}
	if int(resp[1]) != int(qty)*2 {
		return nil, errors.New("bad register byte count")
	}
	regs := make([]uint16, qty)
	for i := 0; i < int(qty); i++ {
		regs[i] = binary.BigEndian.Uint16(resp[2+2*i:])
	}
	return regs, nil
}

func regsToFloat(hi, lo uint16) float64 {
	bits := uint32(hi)<<16 | uint32(lo)
	return float64(math.Float32frombits(bits))
}

func readCtrlIo(addr string) (ctrlIoSnapshot, error) {
	var snap ctrlIoSnapshot
	cli, err := dialModbus(addr, 2*time.Second)
	if err != nil {
		return snap, err
	}
	defer cli.close()

	coils, err := cli.readCoils(0, 32)
	if err != nil {
		return snap, err
	}
	snap.DI = coils[0:16]
	snap.DO = coils[16:32]

	aiRegs, err := cli.readRegs(4, 16)
	if err != nil {
		return snap, err
	}
	aoRegs, err := cli.readRegs(3, 16)
	if err != nil {
		return snap, err
	}
	snap.AI = make([]float64, 8)
	snap.AO = make([]float64, 8)
	for i := 0; i < 8; i++ {
		snap.AI[i] = regsToFloat(aiRegs[2*i], aiRegs[2*i+1])
		snap.AO[i] = regsToFloat(aoRegs[2*i], aoRegs[2*i+1])
	}
	snap.TS = time.Now().Format(time.RFC3339)
	return snap, nil
}

// GetCtrlIo 返回控制器 48 点在线值（工程站 P3 面板）。
