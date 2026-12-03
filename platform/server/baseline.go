package server

import (
	"time"
)

type Baseline struct {
	ProjectID string
	PouName   string
	Body      string
	CRC       uint32
	UpdatedAt string
}

func (s *Store) SaveBaseline(projectID, pou, body string, crc uint32) error {
	_, err := s.db.Exec(`INSERT INTO download_baseline(project_id,pou_name,body,crc,updated_at) VALUES(?,?,?,?,?)
		ON CONFLICT(project_id,pou_name) DO UPDATE SET body=excluded.body,crc=excluded.crc,updated_at=excluded.updated_at`,
		projectID, pou, body, crc, time.Now().Format(time.RFC3339))
	return err
}

func (s *Store) GetBaseline(projectID, pou string) (Baseline, bool) {
	var b Baseline
	err := s.db.QueryRow(`SELECT project_id,pou_name,body,crc,updated_at FROM download_baseline WHERE project_id=? AND pou_name=?`, projectID, pou).
		Scan(&b.ProjectID, &b.PouName, &b.Body, &b.CRC, &b.UpdatedAt)
	return b, err == nil
}

type DiffLine struct {
	Kind string `json:"kind"` // same/add/del
	Old  int    `json:"old,omitempty"`
	New  int    `json:"new,omitempty"`
	Text string `json:"text"`
}

func diffLines(oldBody, newBody string) []DiffLine {
	oldLines := splitLines(oldBody)
	newLines := splitLines(newBody)
	// LCS 动态规划（行数受工程规模限制）。
	n, m := len(oldLines), len(newLines)
	if n*m > 2000000 {
		return nil
	}
	dp := make([][]int, n+1)
	for i := range dp {
		dp[i] = make([]int, m+1)
	}
	for i := n - 1; i >= 0; i-- {
		for j := m - 1; j >= 0; j-- {
			if oldLines[i] == newLines[j] {
				dp[i][j] = dp[i+1][j+1] + 1
			} else if dp[i+1][j] >= dp[i][j+1] {
				dp[i][j] = dp[i+1][j]
			} else {
				dp[i][j] = dp[i][j+1]
			}
		}
	}
	var out []DiffLine
	i, j := 0, 0
	for i < n && j < m {
		if oldLines[i] == newLines[j] {
			out = append(out, DiffLine{Kind: "same", Old: i + 1, New: j + 1, Text: oldLines[i]})
			i++
			j++
		} else if dp[i+1][j] >= dp[i][j+1] {
			out = append(out, DiffLine{Kind: "del", Old: i + 1, Text: oldLines[i]})
			i++
		} else {
			out = append(out, DiffLine{Kind: "add", New: j + 1, Text: newLines[j]})
			j++
		}
	}
	for ; i < n; i++ {
		out = append(out, DiffLine{Kind: "del", Old: i + 1, Text: oldLines[i]})
	}
	for ; j < m; j++ {
		out = append(out, DiffLine{Kind: "add", New: j + 1, Text: newLines[j]})
	}
	return out
}

func splitLines(s string) []string {
	var out []string
	cur := ""
	for _, r := range s {
		if r == '\n' {
			out = append(out, cur)
			cur = ""
		} else {
			cur += string(r)
		}
	}
	out = append(out, cur)
	return out
}
