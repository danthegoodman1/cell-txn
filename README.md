# celltnx

celltnx is a MySQL 8.4 storage engine that runs every transaction at SERIALIZABLE and tracks conflicts per (row, column) cell. It merges rows at commit and lets increments such as `balance = balance + 10` commute, so transactions that share a hot row still commit side by side. Rows live in memory, and [lionturtle](https://github.com/danthegoodman1/lionturtle) stores them durably.

With 128 clients transferring money through one account, celltnx committed **72,103 transfers per second** and InnoDB committed **1,660**. Both ran at SERIALIZABLE with sync on commit. That puts celltnx at **43.4×** InnoDB's rate on the hot account and **7.2×** on the one-warehouse TPC-C subset.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/speedup-dark.svg">
  <img src="docs/images/speedup-light.svg" alt="Successful commits per second at 128 clients. Relative to InnoDB SERIALIZABLE, celltnx ranges from 1.12× for uniform transfers to 96.1× for one hot account with 1 ms pauses. The Performance table gives all eight results.">
</picture>

See the [AWS comparison](BENCHMARKS.md#aws-comparison) for all workloads, raw results and reproduction steps. [DESIGN.md](DESIGN.md#compared-with-innodb) details how celltnx differs from InnoDB.

**Status: experimental.** celltnx passes its simulation sweeps, sanitizer builds and MTR suite, and has run in tests and benchmarks only.

## Features

**Cell-level conflicts.** Two transactions on the same row conflict only when one writes a column the other read. TPC-C's NewOrder and Payment update different columns of the same district row, and both commit.

**Commuting increments.** In strict mode, eligible integer updates such as `balance = balance + 10` commute. The engine validates column bounds and supported checks such as `CHECK (balance >= 0)` on the merged row. [Delta eligibility](DESIGN.md#column-tracking-and-deltas) describes when an assignment needs a tracked read.

**Optimistic serializability.** Transactions read a snapshot without taking row locks for ordinary reads and writes. At commit, the engine validates every cell it read against later commits under one global lock. A conflict returns error 1213, `ER_LOCK_DEADLOCK`, which existing retry loops already handle.

**Queued read-modify-writes.** `SELECT … FOR UPDATE` by primary key waits on an advisory row lock, so a hot counter such as TPC-C's next order ID queues instead of rerunning after a conflict.

**Group commit.** One writer thread writes every queued commit to lionturtle as one atomic batch and one sync. After each sync it waits for the clients it just acknowledged, at most as long as the sync took, so a drive with power-loss protection pays almost nothing for the wait.

**Checked by deterministic simulation.** A seeded simulator runs the core through crashes, failed syncs and commits interleaved mid-install, and checks every history for serializability. Sweeps run 30,000 seeds per workload, the simulator must find each of 15 deliberate bugs, and a failing seed replays exactly. An MTR suite tests the engine inside MySQL.

## Performance

The server and client shared one EC2 i7i.12xlarge with 48 vCPUs and one instance-store NVMe drive for data. All comparisons here used MySQL 8.4.13, SERIALIZABLE and sync on commit. Both celltnx revisions used `cell+delta`.

The table shows median **successful commits per second** at 128 clients across three eight-second runs. [Timing](BENCHMARKS.md#interpreting-the-rates) includes retries and time to finish outstanding requests. CHECK rejections and intentional rollbacks contribute no commits. The baseline is celltnx at `398b333`. The final column compares the updated engine (`0df4dd7`) with InnoDB using unrounded medians.

| Workload | InnoDB | Baseline | celltnx | celltnx ÷ InnoDB |
|---|--:|--:|--:|--:|
| One hot account | 1,660 | 72,245 | 72,103 | 43.4× |
| One hot account, 1 ms pauses | 325 | 31,336 | 31,268 | 96.1× |
| Ten hot accounts | 36,518 | 71,955 | 72,628 | 1.99× |
| Uniform transfers | 63,592 | 71,024 | 71,004 | 1.12× |
| TPC-C, 1 warehouse | 741 | 5,506 | 5,353 | 7.2× |
| TPC-C, 4 warehouses | 3,498 | 8,466 | 8,380 | 2.4× |
| Users, heavy skew (θ=0.99, 50% email) | 41,535 | 110,167 | 110,749 | 2.7× |
| Users, mild skew (θ=0.5, 50% email) | 115,416 | 127,641 | 130,630 | 1.13× |

InnoDB holds the hot account's row lock until commit, so every pause inside the transaction delays other transfers. celltnx merges balance changes at commit. At 128 clients it sustained about 72,000 transfers per second with one hot account and 71,000 with uniformly chosen accounts.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/scaling-dark.svg">
  <img src="docs/images/scaling-light.svg" alt="Ledger commits per second at 8, 32, 128 and 256 clients. The hot account limits InnoDB at every client count. With uniform transfers, InnoDB leads at 8 clients.">
</picture>

The [full results](BENCHMARKS.md#aws-comparison) include InnoDB REPEATABLE READ, the other workload mixes and [all four client counts](BENCHMARKS.md#ledger-scaling). The [run log](bench/results/i7i-2026-12-12/durable.log) gives request latency, retries and run-to-run spread.

### Trade-offs

- **Low concurrency.** At 8 clients, InnoDB committed 11,296 uniform transfers per second and celltnx committed 9,357. Each celltnx commit hands off to the store's writer thread and waits for acknowledgement.
- **One commit lock.** Every commit validates and installs under one global lock. At high concurrency, transactions can spend most of their time waiting for it.
- **Tail latency.** On four-warehouse TPC-C at 128 clients, celltnx committed 2.4× as many transactions per second as InnoDB. Request p99 was 128 ms for celltnx and 88 ms for InnoDB in the median-throughput runs.
- **Memory.** Every row stays in memory, so a table must fit in RAM. lionturtle holds the durable copy.
- **Retries without deltas.** A hot read-modify-write that is neither a delta nor a `FOR UPDATE` read reruns after a conflict at commit. The [earlier mode comparison](BENCHMARKS.md#hot-accounts) shows the retry cost.
- **Scope.** The engine lacks XA, foreign keys, partitioning, replication, online backup and atomic DDL, and a transaction writes either celltnx tables or InnoDB tables.

## Compared with InnoDB

| | celltnx | InnoDB |
|---|---|---|
| Concurrency control | Optimistic: validate at commit | Locking: row and gap locks held until commit |
| Conflict unit | (row, column) cell, plus key-range buckets for scans | Row, plus gaps for range reads |
| `c = c + k` | A delta that commutes with other deltas | An exclusive lock on the row |
| Isolation | SERIALIZABLE always | READ UNCOMMITTED through SERIALIZABLE |
| Where conflicts surface | 1213 at commit, or when a `FOR UPDATE` wait refreshes the snapshot | 1213 on deadlock and 1205 on lock timeout, during statements |
| `SELECT … FOR UPDATE` | Advisory lock on primary-key reads, then a snapshot refresh | Exclusive row lock |
| Data | Every row in memory; lionturtle holds the durable copy | Buffer pool over on-disk B+trees |
| Commit | One writer batches commits into one lionturtle write and sync | Redo log; concurrent commits share a flush |
| Index types | Primary, secondary and unique | Also prefix, full-text and spatial |
| Columns per table | 63 | 1,017 |

## Quick start

```console
bench/build-mysql.sh release             # MySQL 8.4.13 with ha_celltnx.so
build=~/.cache/celltnx/build-release
$build/bin/mysqld --no-defaults --initialize-insecure --datadir="$PWD/data"
$build/bin/mysqld --no-defaults --datadir="$PWD/data" --plugin-dir="$build/plugin_output_directory" --plugin-load-add=ha_celltnx.so &
$build/bin/mysql -uroot
```

```sql
CREATE DATABASE bank;
USE bank;
CREATE TABLE accounts (id BIGINT PRIMARY KEY, balance BIGINT NOT NULL, CHECK (balance >= 0)) ENGINE=CELLTNX;
INSERT INTO accounts VALUES (1, 1000), (2, 1000);

START TRANSACTION;
UPDATE accounts SET balance = balance - 10 WHERE id = 1;  -- a delta: commutes with other transfers
UPDATE accounts SET balance = balance + 10 WHERE id = 2;
COMMIT;  -- error 1213 on a conflict: rerun the transaction
```

The build needs GCC, CMake, Ninja, Bison, OpenSSL, libaio, libtirpc and Rust; `bench/build-mysql.sh` fetches MySQL and lionturtle into `~/.cache/celltnx`.

## Configuration

System variables, with defaults:

| Variable | Default | Effect |
|---|---|---|
| `celltnx_mode` | `cell+delta` | Conflict tracking: `row`, `cell` or `cell+delta`. Read-only. |
| `celltnx_bucket_bits` | 0 | Low key bits each phantom-tracking bucket spans. Read-only. |
| `celltnx_durable` | ON | Keep tables in a lionturtle store under `<datadir>/celltnx`; OFF keeps them in memory only. Read-only. |
| `celltnx_sync` | ON | Acknowledge a commit once it is synced; OFF acknowledges it once visible. Read-only. |
| `celltnx_commit_delay_us` | 0 | Microseconds the writer waits before each flush, so more commits share a sync. |
| `celltnx_group_wait_us` | 500 | Microseconds the writer may wait after each sync for the clients it acknowledged to commit again; it waits no longer than that sync took. |
| `celltnx_lock_wait_ms` | 1000 | How long a `SELECT … FOR UPDATE` waits for another transaction's row lock; 0 never waits. |

## Documentation

- [DESIGN.md](DESIGN.md): the data model, the commit protocol, durability and recovery, how the engine maps MySQL onto the core, the deterministic simulator, and how celltnx differs from InnoDB.
- [BENCHMARKS.md](BENCHMARKS.md): every benchmark result, CPU profiles, the setup, and the commands to reproduce them.
- [PLAN.md](PLAN.md): the development plan, with the evidence for each finished item and the work that remains.

## Development

```console
./ci.sh                                           # tests in debug, ASan and TSan; golden traces; 30,000-seed sweeps; self-test
cmake --preset release && cmake --build --preset release --target sim
build/release/sim -seeds 30000 -workload tpcc     # one sweep
build/release/sim -seed 1234                      # replay one seed
sim/golden.sh                                     # this tree's simulator traces against the last commit's
store/lionturtle/check/run.sh ~/ltcheck           # lionturtle under engine-shaped load, kill -9 and failed syncs
(cd ~/.cache/celltnx/build-release/mysql-test && ./mtr --suite=celltnx)
bench/compare-mysql.sh out.csv 8s 3 1             # InnoDB and every celltnx mode, fsync per commit
bench/median.sh out.csv                           # median of each configuration's runs
```

| Path | Contents |
|---|---|
| `core/` | transactions, multiversion rows, skiplists, secondary indexes, the commit protocol and the durability queue |
| `engine/` | the MySQL handler, `ha_celltnx.cc`, its `FOR UPDATE` row locks, `row_locks.h`, and its MTR suite |
| `store/lionturtle/` | the lionturtle store, its fetch script and its stress and crash checks |
| `check/` | operation recorder and serializability checker |
| `workload/` | the random, users and TPC-C workloads |
| `sim/` | the deterministic simulator |
| `tests/` | unit, scenario and stress tests |
| `bench/` | the MySQL build and benchmark scripts, the `sqlbench` client, and results |
