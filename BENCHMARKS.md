# Benchmarks

## AWS comparison

On December 12, 2026, we ran the [README](README.md#performance) workloads on one EC2 i7i.12xlarge. The server and client shared a Xeon Platinum 8559C with 24 cores and 48 threads. Data lived on one 3.75 TB instance-store NVMe drive formatted with ext4. The [host details](bench/results/i7i-2026-12-12/host.txt) include the OS, kernel and mount.

The **baseline** is main at [`398b333`](https://github.com/danthegoodman1/cell-txn/commit/398b3330b4d3726e9bf234397c081487c847d8ad). The **updated** engine is [`0df4dd7`](https://github.com/danthegoodman1/cell-txn/commit/0df4dd716e965573a26ba2d2477219f607e48b39). Both plugins use `cell+delta`, SERIALIZABLE and lionturtle v0.5.3. All four configurations used the same MySQL 8.4.13 executable (RelWithDebInfo, GCC 15.2) and the same [SQL driver](bench/sqlbench/main.go) from the updated revision, built with Go 1.26.5. **S** and **RR** denote InnoDB at SERIALIZABLE and REPEATABLE READ. The README compares both engines at SERIALIZABLE.

Each rate is the median **successful commits per second** over three runs. The driver admits requests for eight seconds, then waits for all clients to finish. Rates include this extra time. Ratios and percentage changes use the unrounded medians. The [raw CSV](bench/results/i7i-2026-12-12/durable.csv) records every run. The [log](bench/results/i7i-2026-12-12/durable.log) includes binary hashes, server settings, audits and the spread of each group, calculated as (maximum − minimum) ÷ median. Small differences can fall within run-to-run variation.

Across 336 samples, the driver recorded 125,747,710 commits, 871,001 rejected transfers and 7,861 intentional NewOrder rollbacks. There were no unexpected errors. All 144 ledger audits and all 72 TPC-C audits passed.

At 128 clients, the updated engine sustained 43.4× InnoDB SERIALIZABLE's commit rate for one hot account and 1.12× for uniform transfers. Both ledger medians were within 0.2% of the baseline. One-warehouse TPC-C fell 2.8% against the baseline, with overlapping ranges of 5,421–5,569 commits/s for the baseline and 5,257–5,517 for the updated engine.

### 128 clients

| Workload | InnoDB S | InnoDB RR | Baseline | Updated | Change vs baseline | Updated ÷ S |
|---|---:|---:|---:|---:|---:|---:|
| One hot account | 1,660 | 1,731 | 72,245 | 72,103 | -0.2% | 43.4× |
| One hot account, 1 ms pauses | 325 | 320 | 31,336 | 31,268 | -0.2% | 96.1× |
| Ten hot accounts | 36,518 | 36,865 | 71,955 | 72,628 | +0.9% | 1.99× |
| Uniform transfers | 63,592 | 63,262 | 71,024 | 71,004 | 0.0% | 1.12× |
| TPC-C, 1 warehouse | 741 | 907 | 5,506 | 5,353 | -2.8% | 7.2× |
| TPC-C, 4 warehouses | 3,498 | 5,619 | 8,466 | 8,380 | -1.0% | 2.4× |
| TPC-C, 1 warehouse, 1 ms pauses | 99 | 107 | 282 | 273 | -3.4% | 2.8× |
| Users, θ=0.50, 50% email | 115,416 | 129,074 | 127,641 | 130,630 | +2.3% | 1.13× |
| Users, θ=0.90, 50% email | 71,404 | 73,180 | 116,568 | 117,821 | +1.1% | 1.65× |
| Users, θ=0.99, 0% email | 29,284 | 28,972 | 70,663 | 71,406 | +1.1% | 2.4× |
| Users, θ=0.99, 50% email | 41,535 | 41,001 | 110,167 | 110,749 | +0.5% | 2.7× |
| Users, θ=0.99, 90% email | 61,289 | 60,230 | 121,725 | 126,513 | +3.9% | 2.1× |

Throughput and latency sometimes moved in different directions. At four warehouses, the updated engine committed 8,380 transactions/s and InnoDB S committed 3,498. Request p99 was 128.43 ms and 87.92 ms, respectively, in the median-throughput runs.

### 32 clients

| Workload | InnoDB S | InnoDB RR | Baseline | Updated | Change vs baseline | Updated ÷ S |
|---|---:|---:|---:|---:|---:|---:|
| One hot account | 1,300 | 1,203 | 54,062 | 53,623 | -0.8% | 41.3× |
| One hot account, 1 ms pauses | 323 | 323 | 6,982 | 6,969 | -0.2% | 21.6× |
| Ten hot accounts | 38,757 | 39,954 | 53,138 | 54,034 | +1.7% | 1.39× |
| Uniform transfers | 48,120 | 48,451 | 52,371 | 51,313 | -2.0% | 1.07× |
| TPC-C, 1 warehouse | 561 | 890 | 3,256 | 3,282 | +0.8% | 5.8× |
| TPC-C, 4 warehouses | 1,949 | 3,705 | 4,592 | 4,604 | +0.3% | 2.4× |
| TPC-C, 1 warehouse, 1 ms pauses | 79 | 97 | 253 | 265 | +4.7% | 3.4× |
| Users, θ=0.50, 50% email | 96,423 | 106,885 | 111,421 | 113,318 | +1.7% | 1.18× |
| Users, θ=0.90, 50% email | 100,900 | 102,397 | 105,984 | 107,301 | +1.2% | 1.06× |
| Users, θ=0.99, 0% email | 29,198 | 30,188 | 69,329 | 71,461 | +3.1% | 2.4× |
| Users, θ=0.99, 50% email | 54,795 | 53,885 | 100,507 | 103,269 | +2.7% | 1.88× |
| Users, θ=0.99, 90% email | 101,354 | 100,038 | 93,666 | 94,446 | +0.8% | 0.93× |

InnoDB S led on the most skewed users workload with 90% email updates at 32 clients. At 128 clients, the updated engine led on the same mix.

### Ledger scaling

| Clients | Workload | InnoDB S | InnoDB RR | Baseline | Updated | Change vs baseline | Updated ÷ S |
|---:|---|---:|---:|---:|---:|---:|---:|
| 8 | One hot account | 1,056 | 1,225 | 9,048 | 9,202 | +1.7% | 8.7× |
| 32 | One hot account | 1,300 | 1,203 | 54,062 | 53,623 | -0.8% | 41.3× |
| 128 | One hot account | 1,660 | 1,731 | 72,245 | 72,103 | -0.2% | 43.4× |
| 256 | One hot account | 1,476 | 1,517 | 76,669 | 76,100 | -0.7% | 51.6× |
| 8 | Uniform transfers | 11,296 | 11,283 | 8,320 | 9,357 | +12.5% | 0.83× |
| 32 | Uniform transfers | 48,120 | 48,451 | 52,371 | 51,313 | -2.0% | 1.07× |
| 128 | Uniform transfers | 63,592 | 63,262 | 71,024 | 71,004 | 0.0% | 1.12× |
| 256 | Uniform transfers | 47,524 | 45,883 | 73,617 | 73,841 | +0.3% | 1.55× |

At 8 clients, InnoDB S led on uniform transfers. This was also the most variable uniform case. The 12.5% difference between celltnx revisions there came with a 10.8% spread for the baseline and 16.0% for the updated engine.

### Workloads and server settings

- **Ledger** transfers 1–100 units between two of 1,000 accounts and records the transfer in the same transaction. A hot transfer picks one hot and one cold account. Uniform transfers pick any two distinct accounts. The audit checks each final balance and compares the number of ledger entries with the number of commits.
- **TPC-C** uses the NewOrder and Payment subset in a 45 to 43 ratio, with ten districts per warehouse, 100 customers per district and 5,000 items. The audit checks consistency conditions 1–4. These are application-level commits across both transaction types. This subset does not produce a certified tpmC score.
- **Users** picks one of 1,000 rows using a Zipf distribution with skew θ. The email percentage is the chance of changing that column. Other requests change the wallet balance.

With 1 ms pauses, the driver sleeps before each query and write inside the transaction. Each sample starts with a newly loaded database. Each round rotates the order of three fresh servers, one for InnoDB (S followed by RR), one for the baseline and one for the updated plugin. They run sequentially over loopback TCP with binary logging off, a 4 GiB InnoDB buffer pool, `innodb_flush_log_at_trx_commit=1`, `celltnx_durable=ON` and `celltnx_sync=ON`.

### Reproduce the comparison

Start with a dedicated Ubuntu host with instance storage mounted at `/mnt/nvme`, GCC, CMake, Ninja, Bison, the OpenSSL, libaio and libtirpc development packages, Rust, Go 1.26 and Python 3. Run these commands from this checkout with both revisions available locally. The two builds share the MySQL source and build directories. Each revision keeps a separate copy of its plugins.

```bash
set -eo pipefail
MYSQL_ROOT=$(mktemp -d /mnt/nvme/celltnx.XXXXXX)
export MYSQL_ROOT
for rev in 398b333 0df4dd7; do
  dir="$MYSQL_ROOT/$rev"
  mkdir "$dir"
  git archive "$rev" | tar -x -C "$dir"
  "$dir/bench/build-mysql.sh" release
  cp -a "$MYSQL_ROOT/build-release/plugin_output_directory" "$dir/plugins"
done
export MAIN_PLUGIN_DIR="$MYSQL_ROOT/398b333/plugins"
export STACK_PLUGIN_DIR="$MYSQL_ROOT/0df4dd7/plugins"
bench/compare-revisions.sh durable.csv 8s 2>&1 | tee durable.log
bench/median.sh durable.csv
python3 bench/plot.py durable.csv docs/images
```

For this run we built the binaries ahead of time and copied them to the instance. Set `SQLBENCH` to the absolute path of an existing driver to reuse it. Otherwise the script builds the driver once. The benchmark removes each temporary data directory on exit. The build tree remains under `MYSQL_ROOT`.

## Interpreting the rates

The current `sqlbench` reports successful commits and completed requests separately. Both rates use elapsed time through the last worker finishing, including retries. A completed request is a commit, an intentional rollback or a CHECK rejection. Retry counts per request and p50/p99 cover this whole population, including backoff. The ledger audit checks the number of persisted entries against the commit counter. Unexpected errors and failed audits stop the run before CSV output.

The [older i7i CSVs](bench/results/i7i/) report completed requests divided by the requested duration. The legacy `commits_per_s` field included ledger overdrafts and intentional NewOrder rollbacks. It also counted requests that finished after the deadline. Those files lack the counts and elapsed time needed to recover exact commit rates.

Use a fresh CSV for current runs. The driver records each outcome count and elapsed seconds. `bench/median.sh` labels historical rates as `completed/s` and current rates as `commits/s`, and rejects mixed schemas, runs with errors and rates inconsistent with the raw counts.

## Local index and transaction measurements

This comparison uses MySQL 8.4.13 on a Linux x86-64 workstation with an Intel Core Ultra 9 285. The [individual query timings](bench/results/index-scaling/queries.csv) and [request counts](bench/results/index-scaling/requests.csv) use `base` for main at `398b333` and `plugin` for the stack at `d03d910`. Both use the corrected driver from `8bc2d8c`. Each plugin ran in its own fresh server with a local Unix socket, binary logging disabled, and CELLTNX durability, sync and cell+delta enabled. Data directories were on tmpfs. This measures CPU and software overhead. Physical sync latency requires separate testing on persistent storage.

### Distinct unique keys

Each sample inserts ascending `(id, k) = (i, i)` pairs into a fresh table with an INT primary key and an INT NOT NULL unique secondary key. Timings cover one multi-value INSERT and its commit, measured between server timestamps. The table gives the median of three runs. Every resulting count was verified.

| Rows | Main (ms) | Stack (ms) | Speedup |
|---:|---:|---:|---:|
| 1,000 | 14.66 | 3.21 | 4.6× |
| 2,000 | 50.75 | 4.76 | 10.7× |
| 4,000 | 196.08 | 10.13 | 19.3× |
| 8,000 | 770.45 | 18.98 | 40.6× |

`Index.DistinctClaims` counts 8,000 key evaluations before commit for 8,000 distinct inserts. The equivalent counter in the original review recorded 32,004,000. This isolates the effect of looking up the last claimant in the entry's read slot.

### Ordered LIMIT 1

For each size, the primary key is `id = 0 … N−1` and a nonunique secondary index covers `k = N−id`. Queries select the first ID using each forced index in each direction. Each cell shows **main / stack** in microseconds, the median of 11 result-checked queries after one warmup. Server timestamps bracket the query, so short timings include protocol overhead.

| Rows | Primary ASC | Primary DESC | Secondary ASC | Secondary DESC |
|---:|---:|---:|---:|---:|
| 1,000 | 139 / 29 | 139 / 27 | 239 / 28 | 240 / 29 |
| 16,000 | 2,123 / 27 | 2,130 / 28 | 4,127 / 28 | 4,154 / 27 |
| 128,000 | 20,840 / 27 | 20,879 / 28 | 41,548 / 27 | 41,586 / 27 |

### Audited transactions

Each ledger run used 16 clients, 1,000 accounts, two seconds of new requests and a full audit. The rates below use the actual elapsed time, including outstanding requests. The p99 is from the median-throughput run and includes rejections and retry time. Each row shows the rates from the median run and totals across all three runs.

| Accounts | Build | Commits/s | Completed/s | Request p99 (ms) | Total commits | Total rejections |
|---|---|---:|---:|---:|---:|---:|
| One hot | Main | 72,563 | 72,923 | 0.42 | 436,988 | 2,037 |
| One hot | Stack | 71,192 | 71,537 | 0.42 | 430,109 | 2,315 |
| Uniform | Main | 73,024 | 74,620 | 0.35 | 436,821 | 9,512 |
| Uniform | Stack | 72,534 | 74,292 | 0.35 | 436,438 | 10,408 |

All twelve ledger audits reconciled each balance. A separate count of persisted entries matched the reported commits in every run. Single two-second TPC-C checks with 16 clients, one warehouse, 100 customers per district and 5,000 items also passed their audits. The driver excluded 128 intentional rollbacks on main and 114 on the stack. Median commit rates on the stack were 1.9% lower with one hot account and 0.7% lower with uniform traffic. Request p99 was unchanged to two decimal places. The short runs and run-to-run spread limit conclusions about small differences.

## Historical summary

The rest of this document describes the [original runs](bench/results/i7i/), including the profiles and tests without per-commit sync. Throughput here counts **completed requests**. Use the [AWS comparison](#aws-comparison) above for successful commits.

Every commit syncs to disk before it is acknowledged. InnoDB runs at SERIALIZABLE, and `celltnx` in its cell+delta mode, storing to lionturtle. EC2 i7i.12xlarge with instance-store NVMe, 128 clients, completed requests per second.

| Workload | InnoDB SERIALIZABLE | celltnx cell+delta | Speedup |
|---|---|---|---|
| Hot account, 1 ms pause between statements | 349 | 32,071 | **92×** |
| Hot account | 1,859 | 76,395 | **41×** |
| TPC-C, 1 warehouse | 863 | 6,439 | **7.5×** |
| Users, heavy skew (θ=0.99, 50% disjoint) | 49,218 | 115,498 | **2.3×** |
| TPC-C, 4 warehouses | 3,981 | 9,255 | **2.3×** |
| 10 hot accounts | 39,906 | 77,043 | **1.9×** |
| Uniform transfers | 72,250 | 77,422 | **1.1×** |
| Users, mild skew (θ=0.5) | 122,287 | 130,639 | **1.1×** |

- **Contention sets the gap.** InnoDB holds a hot row's lock from the UPDATE to commit, so transfers through one account run one at a time: about 1,100–1,900 a second on this machine at every client count, with or without fsync. Deltas commute, so `cell+delta` runs a hot account as fast as uniform transfers, with no retries.
- **Without contention, the storage engine is not the limit.** The engines run within 8% of each other from 32 to 128 clients. In a profile of users at θ=0.5 and 128 clients, `celltnx` and lionturtle take 5% of the busy CPU. The kernel's loopback networking and thread wake-ups take 39%, MySQL's parser, executor and protocol 35%, and the benchmark client 21%, and half the machine sits idle: the round trips between client and server set the pace. `celltnx` commits 134,000 a second with `mysqld` on 13.7 cores. InnoDB commits 123,000 on 32.8 cores, 43% of its samples in its redo log and latches. At 256 clients InnoDB's uniform rate falls, and `celltnx` leads 1.5×.
- **At low concurrency, InnoDB commits sooner.** At 8 clients, uniform transfers run 14,827 a second on InnoDB SERIALIZABLE, 21,487 on REPEATABLE READ and 9,799 on `celltnx`: InnoDB's log threads spin through each sync, while each `celltnx` commit sleeps about 170 µs while the store's writer wakes, syncs and wakes it.
- **The commit lock caps the ledger.** From 128 clients, ledger commits queue on `celltnx`'s global commit lock: without fsync, transfers top out near 85,000 a second, hot account or not.

### Setup

An EC2 i7i.12xlarge: an Intel Xeon Platinum 8559C (24 cores, 48 threads, one NUMA node), 384 GiB of RAM, and one 3.75 TB instance-store NVMe drive formatted ext4, on Ubuntu 26.04 with Linux 7.0. A 4 KiB `fdatasync` there takes 18 µs at the median and 20 µs on average (`bench/results/i7i/fsync-latency.txt`).

MySQL 8.4.13 is built from source (RelWithDebInfo, GCC 15.2) by `bench/build-mysql.sh`, with `ha_celltnx.so` loaded beside InnoDB in the same `mysqld`. `celltnx` stores to lionturtle v0.5.3 with its default LZ4 compression. `bench/compare-mysql.sh` starts a fresh server for every configuration with identical flags and drives it with `bench/sqlbench` over TCP from the same machine. Durable runs set `innodb_flush_log_at_trx_commit=1` and `celltnx_sync=ON`; the others set 0 and OFF, though both engines still write their logs. Binary logging is off. Each point is the median of three 8-second runs.

InnoDB runs at SERIALIZABLE and REPEATABLE READ. `celltnx` runs in its three modes: `row` tracks whole rows, `cell` tracks (row, column) cells, and `cell+delta` also lets increments commute. Every mode queues `SELECT … FOR UPDATE` behind advisory row locks ([DESIGN.md](DESIGN.md#select--for-update)); the `-nowait` column turns that off. Retries per transaction appear in parentheses where they are nonzero; InnoDB retries fewer than 0.1 per transaction everywhere. `sqlbench` retries a deadlock after a random 0–1 ms backoff.

### Correctness

| Check | Scope | Result |
|---|---|---|
| Unit and scenario tests | core, key encodings, checker, workloads, threaded stress, row locks, lionturtle store | pass in debug, ASan and TSan builds |
| Simulation sweeps | 30,000 seeds each for random, users and TPC-C, and 30,000 over every workload with a drawn snapshot-refresh rate | 0 failures; 12,000 determinism reruns, 0 mismatches |
| Self-test | 15 deliberate bugs, including a refresh that skips validation | all found, by seed 594 at the latest |
| Store crash test | 8 rounds of `kill -9` during TPC-C on one lionturtle store, half with a 500 µs commit delay | no acknowledged commit lost; recovered state equals the serial replay |
| lionturtle check | `store/lionturtle/check/run.sh`: API edge cases, engine-shaped load with and without syncs, 21 `kill -9` rounds, 3 injected sync failures | every acknowledged commit recovered, checked row by row |
| MTR suite | cells, commit_conflict, deltas, durable (two restarts), for_update, status | 6 of 6 pass |
| Benchmark audits | every TPC-C and ledger run below: TPC-C consistency conditions 1–4; every balance equals its opening plus the ledger's credits minus its debits, and the ledger holds exactly the committed transfers | 178 TPC-C and 316 ledger audits consistent |

TSan runs suppress reports inside lionturtle's Rust code, which TSan does not instrument. Built with TSan instrumentation, lionturtle's own concurrency tests report only the deliberate optimistic reads in its memtable's B-tree, which validate after reading. [PLAN.md](PLAN.md) tracks three checks still to build: a wire-protocol oracle, a `mysqld`-level kill test, and MySQL's own suites run against `celltnx`.

### Hot accounts

The ledger workload moves money between 1,000 accounts. `accounts` holds `(id, balance, opening)` with `CHECK (balance >= 0)`; each transfer moves 1–100 between a hot account and a cold one, in either direction, in one transaction:

```sql
UPDATE accounts SET balance = balance - ? WHERE id = ?;  -- payer
UPDATE accounts SET balance = balance + ? WHERE id = ?;  -- payee
INSERT INTO entries VALUES (?, ?, ?, ?);
```

`hot=1` routes every transfer through one account, `hot=10` through one of ten, and `uniform` picks both accounts at random. Hot accounts open with 10⁹ and cold ones with 1,000, so a cold account occasionally runs dry: that transfer fails the CHECK and rolls back, as on InnoDB. In `cell+delta`, both UPDATEs are deltas, and the engine rechecks the CHECK on each merged balance at commit.

#### fsync per commit

Completed requests/s.

| Shape | Clients | InnoDB SERIALIZABLE | row | cell | cell+delta | cell+delta ÷ InnoDB |
|---|---|---|---|---|---|---|
| 1 hot | 32 | 1,417 | 4,624 (6.30) | 4,567 (6.35) | **56,464** | 40× |
| 10 hot | 32 | 41,233 | 19,911 (0.98) | 20,441 (0.97) | **55,430** | 1.3× |
| uniform | 32 | 52,855 | 51,244 (0.05) | 51,129 (0.05) | **56,230** | 1.1× |
| 1 hot, 1 ms pauses | 32 | 338 | 354 (17.6) | 355 (17.6) | **7,185** | 21× |
| 1 hot | 128 | 1,859 | | | **76,395** | 41× |
| 10 hot | 128 | 39,906 | | | **77,043** | 1.9× |
| uniform | 128 | 72,250 | | | **77,422** | 1.1× |
| 1 hot, 1 ms pauses | 128 | 349 | | | **32,071** | 92× |

At 128 clients and 1 hot, p99 is 147 ms for InnoDB and 5.2 ms for `cell+delta`; with pauses, 766 ms against 6.6 ms. REPEATABLE READ is within 3% of SERIALIZABLE on every ledger row.

#### Clients

1 hot account against uniform transfers; completed requests/s. InnoDB is SERIALIZABLE.

| Clients | InnoDB 1 hot | InnoDB uniform | cell+delta 1 hot | cell+delta uniform | 1 hot: cell+delta ÷ InnoDB |
|---|---|---|---|---|---|
| fsync, 8 | 1,419 | 14,827 | 9,343 | 9,799 | 6.6× |
| fsync, 32 | 1,417 | 52,855 | 56,464 | 56,230 | 40× |
| fsync, 128 | 1,859 | 72,250 | 76,395 | 77,422 | 41× |
| fsync, 256 | 1,706 | 54,771 | 79,375 | 79,703 | 47× |
| no fsync, 8 | 1,091 | 30,756 | 35,483 | 35,332 | 33× |
| no fsync, 32 | 1,213 | 64,562 | 68,875 | 69,154 | 57× |
| no fsync, 128 | 1,825 | 88,401 | 84,144 | 85,220 | 46× |
| no fsync, 256 | 1,641 | 55,686 | 85,053 | 85,391 | 52× |

InnoDB's three 8-client uniform runs with fsync spread from 10,601 to 22,506; REPEATABLE READ gives 21,487 there.

#### No per-commit fsync, 32 clients

Completed requests/s.

| Shape | InnoDB SERIALIZABLE | InnoDB REPEATABLE READ | row | cell | cell+delta | cell+delta ÷ SERIALIZABLE |
|---|---|---|---|---|---|---|
| 1 hot | 1,202 | 1,215 | 4,625 (6.25) | 4,504 (6.29) | **67,221** | 56× |
| 10 hot | 33,307 | 32,920 | 18,152 (1.06) | 18,611 (1.06) | **67,769** | 2.0× |
| uniform | 64,384 | 63,057 | 60,717 (0.07) | 60,052 (0.07) | **68,754** | 1.1× |
| 1 hot, 1 ms pauses | 357 | 363 | 354 (17.6) | 356 (17.5) | **6,814** | 19× |
| 1 hot, prepared statements | 1,369 | 1,362 | | | **72,605** | 53× |

A hot account costs `cell+delta` nothing: at every client count and both fsync settings, 1 hot runs within 5% of uniform, and within 2% from 32 clients up. InnoDB holds the hot row's lock from its UPDATE until commit, so transfers through one account run one at a time, and pauses inside that window divide throughput directly. Both engines make a commit visible and release its locks before syncing it, so fsync leaves InnoDB's hot row alone: 1,202 completed requests/s without it and 1,417 with it at 32 clients.

Without deltas, every concurrent transfer conflicts on the balance: where InnoDB makes a transfer wait its turn, `celltnx` in `row` or `cell` mode aborts it at commit, and the transfer sleeps up to 1 ms and reruns all three statements, about six times per transfer at 32 clients. That still beats InnoDB's hot row here, 3.8× at 32 clients without fsync, but trails `cell+delta` by 15×.

### TPC-C and users

TPC-C runs NewOrder and Payment in TPC-C's 45:43 ratio, with 10 districts per warehouse, 100 customers per district and 5,000 items; the 1 ms think time pauses between statements. Users draws 1,000 rows by a Zipf distribution with skew θ: a share `disjoint` of transactions updates `email`, and the rest change `wallet` by a delta or read it `FOR UPDATE` and write it back.

#### fsync per commit

Completed requests/s.

| Workload | Clients | InnoDB SERIALIZABLE | InnoDB REPEATABLE READ | row | cell | cell+delta |
|---|---|---|---|---|---|---|
| TPC-C, 1 warehouse | 32 | 609 | 987 | 1,073 (5.78) | 1,648 (4.94) | **3,876** (0.02) |
| TPC-C, 4 warehouses | 32 | 2,264 | 4,263 | 1,686 (2.11) | 3,682 (1.01) | **5,184** (0.01) |
| TPC-C, 1 warehouse, 1 ms think | 32 | 89 | 105 | 61 (6.98) | 195 (9.06) | **267** (0.04) |
| users θ=0.5, 50% disjoint | 32 | 112,747 | 113,894 | 109,017 (0.01) | 110,930 (0.01) | 112,082 |
| users θ=0.9, 50% disjoint | 32 | 107,013 | 108,238 | 56,306 (0.08) | 93,991 (0.05) | 106,458 (0.02) |
| users θ=0.99, 0% disjoint | 32 | 34,299 | 34,530 | 27,103 (0.08) | 27,243 (0.09) | **72,686** |
| users θ=0.99, 50% disjoint | 32 | 63,028 | 63,120 | 36,172 (0.10) | 68,064 (0.07) | **99,883** (0.03) |
| users θ=0.99, 90% disjoint | 32 | 108,608 | 108,101 | 72,836 (0.12) | 97,025 (0.09) | 95,504 (0.09) |
| TPC-C, 1 warehouse | 128 | 863 | 1,070 | | | **6,439** (0.02) |
| TPC-C, 4 warehouses | 128 | 3,981 | 6,262 | | | **9,255** (0.02) |
| TPC-C, 1 warehouse, 1 ms think | 128 | 118 | 127 | | | **330** (0.13) |
| users θ=0.5, 50% disjoint | 128 | 122,287 | 122,584 | | | **130,639** (0.03) |
| users θ=0.9, 50% disjoint | 128 | 82,361 | 82,002 | | | **121,369** (0.06) |
| users θ=0.99, 0% disjoint | 128 | 33,544 | 33,637 | | | **75,484** |
| users θ=0.99, 50% disjoint | 128 | 49,218 | 47,513 | | | **115,498** (0.07) |
| users θ=0.99, 90% disjoint | 128 | 71,796 | 70,473 | | | **125,482** (0.41) |

InnoDB leads by more than 1% on one row, users at θ=0.99 with 90% disjoint at 32 clients, by 14%; without fsync, `cell+delta` runs that row at 3.1× InnoDB.

#### No per-commit fsync, 32 clients

Completed requests/s.

| Workload | InnoDB SERIALIZABLE | InnoDB REPEATABLE READ | row | cell | cell+delta | cell+delta without waits |
|---|---|---|---|---|---|---|
| TPC-C, 1 warehouse | 579 | 915 | 1,124 (5.49) | 1,677 (4.84) | **4,104** (0.02) | 1,985 (1.31) |
| TPC-C, 4 warehouses | 2,012 | 3,954 | 1,719 (2.09) | 3,749 (1.02) | **5,263** (0.01) | 4,726 (0.32) |
| TPC-C, 1 warehouse, 1 ms think | 90 | 109 | 64 (6.14) | 190 (8.64) | **283** (0.02) | 228 (1.44) |
| users θ=0.5, 50% disjoint | 181,776 | 183,793 | 172,628 (0.03) | 180,712 (0.01) | 183,732 (0.01) | |
| users θ=0.9, 50% disjoint | 95,062 | 93,713 | 53,324 (0.05) | 93,670 (0.03) | **177,475** (0.03) | |
| users θ=0.99, 0% disjoint | 25,416 | 25,213 | 28,593 (0.07) | 29,129 (0.07) | **87,612** | |
| users θ=0.99, 50% disjoint | 37,945 | 40,153 | 38,713 (0.06) | 60,659 (0.04) | **163,607** (0.03) | |
| users θ=0.99, 90% disjoint | 69,756 | 67,964 | 66,771 (0.05) | 214,609 (0.12) | **219,012** (0.11) | |

On TPC-C at 1 warehouse, `cell+delta` completed requests at 7.1× the rate of InnoDB SERIALIZABLE and 4.5× REPEATABLE READ without fsync, and 6.4× and 3.9× with it. Cell tracking alone gains 49% over row tracking. Deltas give the rest: Payment's `W_YTD` and `D_YTD` increments commute, and the only hot read-modify-write left, NewOrder's `D_NEXT_O_ID`, queues behind its FOR UPDATE lock. Without those waits it reruns after a commit-time conflict instead, and throughput falls to 1,985. In users, skew without disjoint columns (θ=0.99, 0%) defeats `row` and `cell`, while deltas keep `cell+delta` 3.4× ahead of InnoDB without fsync.

#### Prepared statements

No per-commit fsync, 32 clients; completed requests/s.

| Workload | InnoDB SERIALIZABLE | InnoDB REPEATABLE READ | cell+delta |
|---|---|---|---|
| TPC-C, 1 warehouse | 663 | 1,030 | **5,045** |
| TPC-C, 4 warehouses | 2,215 | 4,660 | **6,485** |
| TPC-C, 1 warehouse, 1 ms think | 94 | 108 | **288** |
| users θ=0.5, 50% disjoint | 185,548 | 185,952 | 187,050 |
| users θ=0.9, 50% disjoint | 95,877 | 94,821 | **183,424** |
| users θ=0.99, 0% disjoint | 25,759 | 26,072 | **94,481** |
| users θ=0.99, 50% disjoint | 40,057 | 39,561 | **173,439** |
| users θ=0.99, 90% disjoint | 67,097 | 66,658 | **226,522** |
| ledger, 1 hot | 1,369 | 1,362 | **72,605** |
| ledger, 10 hot | 38,217 | 38,464 | **70,926** |
| ledger, uniform | 67,137 | 67,109 | **71,350** |

Prepared statements skip parsing in both engines, so the ratios hold: 7.6× on TPC-C at 1 warehouse and 53× on the hot account.

### Where the time goes

Profiles with fsync per commit, in `bench/results/i7i/profile/`: `top` for CPU per process and per thread, `perf record -a` for samples by binary and symbol, `perf trace -s` for system calls per thread, and `perf sched` for wake-up delays.

#### 128 clients, no contention

Users at θ=0.5, one 30-second run per engine.

| | Completed requests/s | p50 | `mysqld` CPU | `sqlbench` CPU | Machine idle |
|---|---|---|---|---|---|
| `celltnx` cell+delta | 133,766 | 854 µs | 13.7 cores | 8.9 cores | 53% |
| InnoDB SERIALIZABLE | 123,172 | 619 µs | 32.8 cores | 6.3 cores | 17% |

InnoDB's connection threads spend 43% of all samples in its redo log and latches: `log_write_up_to` 20.0%, `rw_lock_s_lock_spin` 8.2%, `log_sync_point` 7.2%, `rw_lock_x_lock_func` 5.4% and a mutex's `enter` 2.5%. Of the busy CPU in the `celltnx` run, with idle time excluded:

| Where | Share |
|---|---|
| Kernel: loopback networking and thread wake-ups, for client and server | 39% |
| MySQL's parser, executor and protocol | 35% |
| Benchmark client (`sqlbench`), much of it goroutine scheduling | 21% |
| `celltnx` and lionturtle | 5% |

Neither engine runs out of CPU. Each transaction makes several round trips between the client and MySQL over loopback TCP, each waking a client goroutine and a server thread, and those round trips cap both engines. The client shares the machine with the server; a separate client machine was not measured. `celltnx`'s store writer runs at 64% of a core, and its p50 is 38% above InnoDB's.

#### 8 clients, uniform transfers

| | Completed requests/s | p50 | Blocking waits per connection, 5 s |
|---|---|---|---|
| `celltnx` cell+delta | 9,607 | 557 µs | 18,086 `futex` calls, 1,017 ms |
| InnoDB SERIALIZABLE | 15,884 | 264 µs | 604 `futex` calls, 49 ms |

InnoDB's log writer thread never sleeps: in a 3-second sample it ran for 2,965 ms and switched out 1,826 times, and its flush thread called `fdatasync` 19,000 times a second. Its connection threads spin until their commit is durable. `celltnx`'s writer wrote 4,800 times a second, one direct `pwritev2` of two commits, 31 µs each, and spent two-thirds of its time waiting for work. Each commit wakes the writer and is woken in turn, so a connection sleeps about 170 µs per commit.

#### Engine profile

`perf record` of `mysqld` and the engine's counters over 10 seconds of `cell+delta` runs without fsync:

| Workload | SQL layer (`mysqld`) | Kernel | libc | `ha_celltnx.so` | Commit-lock hold per commit | Commit-lock wait per commit |
|---|---|---|---|---|---|---|
| TPC-C, 1 warehouse, 32 clients | 55% | 24% | 9% | 7.2% | 17 µs | 4 µs |
| ledger, 1 hot, 128 clients | 45% | 30% | 12% | 9.6% | 7.5 µs | 1.2 ms |

`ha_celltnx.so` includes lionturtle, which links into it. TPC-C holds the commit lock about 6% of the time, and its latency comes from statements: in those 10 seconds, 35,800 commits made 15,700 FOR UPDATE waits and 16,800 snapshot refreshes; 11 refreshes and 1.7% of commits conflicted.

The ledger at 128 clients queues on the commit lock. Each commit holds it 7.5 µs and waits 1.2 ms for it, most of a transfer's 1.4 ms p50, so about 100 of the 128 connections wait on the lock at any moment. Hand-offs between waiters stretch each commit's turn to about 12 µs. The ledger tops out near that rate, 85,000 transfers a second without fsync, with one hot account or none, at 128 and 256 clients alike.

#### Group wait

After each sync, the store's writer may wait for the clients it just acknowledged to commit again, so they share the next sync. The wait lasts at most `celltnx_group_wait_us` or as long as the previous flush took, whichever is less: tens of microseconds on this drive. `group-wait.csv` holds runs with the cap at 50 µs and at 0, which turns the wait off.

| 128 clients, fsync | 500 µs (default) | 50 µs | 0 |
|---|---|---|---|
| users θ=0.5 | 130,639 | 136,409 | 135,311 |
| ledger, 1 hot | 76,395 | 78,518 | 78,327 |
| ledger, uniform | 77,422 | 79,676 | 78,649 |
| TPC-C, 1 warehouse | 6,439 | 6,402 | 6,397 |

Each column comes from a separate server run, and the three stay within 5% of each other.

### What the numbers say

- **Contention is where `celltnx` wins.** A hot account serializes InnoDB at 1,100–1,900 completed requests/s whatever the clients or fsync; `cell+delta` runs it at 56,000–85,000 from 32 clients up, 40–57× InnoDB.
- **Long transactions widen the gap.** InnoDB holds a row lock across every pause inside the transaction, and a delta holds nothing: 92× with 1 ms pauses and fsync at 128 clients.
- **Every part of the design pays on TPC-C.** Cell tracking, deltas and FOR UPDATE queueing together give 6.4–7.6× InnoDB SERIALIZABLE at 1 warehouse, and still 2.3–2.9× at 4 warehouses.
- **Optimism needs deltas under skew.** `row` and `cell` retry about six times per transfer on a hot account; `cell+delta` retries none.
- **Hot rows queue cheaply.** Users at θ=0.99 and 128 clients, where FOR UPDATE readers and deltas meet on a few hot rows, run at 1.7–2.3× InnoDB.
- **Without contention, everything around the engine sets the pace.** The storage engine takes 5% of the busy CPU; MySQL, the kernel's networking and the client take the rest. From 32 to 128 clients, throughput ties within 8%, and `celltnx` gets there on less than half InnoDB's CPU; at 256 clients InnoDB's uniform rate falls and `celltnx` leads 1.5×.
- **Two costs remain in `celltnx`'s commit path.** At 8 clients each commit sleeps through two thread handoffs, so InnoDB commits 1.5–2.2× faster. From 128 clients, the global commit lock caps the ledger near 85,000 transfers a second. A committing thread could flush its own group instead of handing it to the writer, and one holder of the commit lock could commit the transactions queued behind it.

### Reproducing the historical workloads

Use the original driver at `398b333` to reproduce the historical accounting. The current driver reports successful commits separately.

On an i7i.12xlarge running Ubuntu 26.04, format one instance-store drive as ext4 at `/mnt/nvme`, install the toolchain (GCC, CMake, Ninja, Bison, OpenSSL, libaio, libtirpc, Go 1.26, Rust 1.97), clone the repository there and set `MYSQL_ROOT=/mnt/nvme/celltnx`, so the build and the data directories live on the instance store. Then:

```
bench/build-mysql.sh release
bench/compare-mysql.sh durable.csv 8s 3 1
CLIENTS=128 MODES=cell+delta bench/compare-mysql.sh durable.csv 8s 3 1
for n in 8 256; do CLIENTS=$n MODES=cell+delta WORKLOADS="ledger-hot1 ledger-hot0" bench/compare-mysql.sh durable-clients.csv 8s 3 1; done
for w in 0 50; do CLIENTS=128 ONLY=celltnx MODES=cell+delta EXTRA=--celltnx-group-wait-us=$w LABEL=-gw$w WORKLOADS="tpcc1 users0.5 ledger-hot1 ledger-hot0" bench/compare-mysql.sh group-wait.csv 8s 3 1; done
bench/compare-mysql.sh nosync.csv 8s 3 0
EXTRA=--celltnx-lock-wait-ms=0 LABEL=-nowait ONLY=celltnx MODES=cell+delta WORKLOADS="tpcc1 tpcc4 tpcc1-think" bench/compare-mysql.sh nosync.csv 8s 3 0
PREPARE=1 MODES=cell+delta bench/compare-mysql.sh nosync.csv 8s 3 0
for n in 8 32 128 256; do CLIENTS=$n MODES=cell+delta WORKLOADS="ledger-hot1 ledger-hot0" bench/compare-mysql.sh ledger-clients.csv 8s 3 0; done
bench/median.sh durable.csv
./ci.sh
```

`ONLY=celltnx` skips InnoDB. To compare plugin builds on one machine, copy each build's `plugin_output_directory` aside and run them in turn with `EXTRA=--plugin-dir=DIR LABEL=-NAME`; `row-locks/` compares the FOR UPDATE queue (`-queue`) that way with a lock that woke every waiter of a shard (`-wake-all`). The CSVs and logs are in `bench/results/i7i/`.
