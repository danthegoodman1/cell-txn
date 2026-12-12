package main

import (
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/go-sql-driver/mysql"
)

func TestOutcomes(t *testing.T) {
	var n counters
	for _, x := range []struct {
		err  error
		want outcome
	}{
		{nil, complete},
		{errRollback, complete},
		{fmt.Errorf("wrapped: %w", &mysql.MySQLError{Number: 3819}), complete},
		{&mysql.MySQLError{Number: 1213}, retry},
		{&mysql.MySQLError{Number: 1205}, retry},
		{errors.New("failed statement"), failed},
	} {
		if got := n.record(x.err); got != x.want {
			t.Fatalf("record(%v) = %v, want %v", x.err, got, x.want)
		}
	}
	r := n.result(2*time.Second, []time.Duration{3, 1, 2})
	if r.commits != 1 || r.rolledBack != 1 || r.rejected != 1 || r.retries != 2 || r.errors != 1 ||
		r.rate(r.commits) != 0.5 || r.rate(r.completed()) != 1.5 || r.retryRate() != 2.0/3 || r.p50 != 2 {
		t.Fatalf("incorrect accounting: %+v", r)
	}
	checks := ledgerChecks(r)
	if ch := checks[len(checks)-1]; ch.q != "SELECT COUNT(*) FROM entries" || ch.want != 1 {
		t.Fatalf("entry count must equal commits: %+v", ch)
	}
}

func TestCSV(t *testing.T) {
	path := filepath.Join(t.TempDir(), "results.csv")
	c := config{workload: "ledger", clients: 3, hot: 1}
	r := result{commits: 20, rolledBack: 2, rejected: 4, retries: 13, elapsed: 2 * time.Second}
	for range 2 {
		if err := appendCSV(path, "test", c, r); err != nil {
			t.Fatal(err)
		}
	}
	data, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	row := "test,ledger,0,0.00,0.00,3,0.0,10.000000,0.500,0.00,0.00,0,1,20,2,4,13,2.000000000,13.000000\n"
	if string(data) != header+"\n"+row+row {
		t.Fatalf("unexpected CSV: %s", data)
	}
	median := func(want string) {
		t.Helper()
		out, err := exec.Command("../median.sh", path).CombinedOutput()
		if want == "" {
			if err == nil {
				t.Fatalf("accepted invalid input: %s", out)
			}
		} else if err != nil || !strings.Contains(string(out), want) {
			t.Fatalf("median: %s %v, want %q", out, err, want)
		}
	}
	median("10 commits/s")
	write := func(s string) {
		t.Helper()
		if err := os.WriteFile(path, []byte(s), 0600); err != nil {
			t.Fatal(err)
		}
	}
	legacy := "system,workload,warehouses,theta,disjoint,clients,think_ms,commits_per_s,retries_per_txn,p50_ms,p99_ms,errors,hot\ntest,ledger,0,0,0,3,0,13,0,0,0,0,1\n"
	write(legacy)
	median("13 completed/s")
	if err := appendCSV(path, "test", c, r); err == nil {
		t.Fatal("appended to legacy CSV")
	}
	write(header + "\n" + strings.Replace(row, "10.000000", "11.000000", 1))
	median("")
	write(header + "\n" + strings.Replace(row, "13.000000", "10.000000", 1))
	median("")
	write(header + "\ntest,tpcc,1,0,0,16,0,23527,0.015,0,0,0,,23527,128,0,358,1,23655\n")
	median("retries/request 0.02")
	write(legacy + row)
	median("")
	write(header + "\n" + strings.Replace(row, ",0,1,20,", ",1,1,20,", 1))
	median("")
}
