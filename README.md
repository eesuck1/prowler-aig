# prowler-aig

Evolutionary synthesis of small and-inverter graphs (AIGs) from truth tables.
Cartesian genetic programming searches for circuits with the fewest AND nodes,
a library of reusable modules grows from the solutions it finds, and exact SAT
synthesis rewrites small parts of every circuit between evolution stages.

The program is written in C17 for Windows (MSVC, AVX2) and shows the search
live in a raylib window.

## Results

### IWLS 2022 contest functions

The [IWLS 2022 programming contest](external/iwls2022) asked for AIGs with the
fewest AND nodes for 100 functions given as truth tables, up to 16 inputs. We
have run 38 tasks so far, taken in order of the contest record up to 77 (ex38
and ex47 crashed and wait for a rerun, ex13 and ex14 are not run yet), and found
a circuit for 35 of them: 8 are smaller than the best contest submission, 22 equal it and
5 are larger. Every circuit is in [`results/iwls2022`](results/iwls2022) as
AIGER and was checked against the truth table with ABC:

```
yosys-abc -c "read_truth -xf external/iwls2022/benchmarks/ex51.truth; cec -n results/iwls2022/ex51.aig"
```

| task | inputs | outputs | contest best | ours |
|---|---|---|---|---|
| ex10 | 5 | 1 | 10 | 10 |
| ex54 | 8 | 2 | 12 | 12 |
| ex35 | 7 | 2 | 15 | 15 |
| ex41 | 5 | 3 | 17 | 17 |
| ex16 | 5 | 5 | 18 | 18 |
| ex50 | 8 | 2 | 18 | 18 |
| ex52 | 8 | 2 | 19 | 19 |
| ex11 | 7 | 1 | 20 | 20 |
| ex00 | 6 | 1 | 23 | 23 |
| ex03 | 8 | 1 | 24 | 24 |
| ex17 | 6 | 6 | 24 | 24 |
| ex01 | 6 | 1 | 27 | 27 |
| ex42 | 7 | 3 | 28 | 28 |
| **ex51** | 8 | 2 | 29 | **27** |
| ex56 | 12 | 3 | 29 | 29 |
| ex92 | 10 | 3 | 29 | 30 |
| ex12 | 9 | 1 | 30 | 32 |
| ex18 | 7 | 7 | 32 | 33 |
| ex46 | 5 | 8 | 32 | 32 |
| ex43 | 8 | 4 | 37 | 37 |
| ex19 | 8 | 8 | 38 | 38 |
| ex05 | 10 | 1 | 39 | 42 |
| ex28 | 7 | 10 | 39 | 39 |
| **ex29** | 9 | 1 | 39 | **37** |
| ex49 | 7 | 10 | 39 | 39 |
| **ex53** | 8 | 2 | 40 | **36** |
| ex62 | 16 | 4 | 40 | 40 |
| ex32 | 15 | 9 | 44 | 44 |
| ex34 | 9 | 5 | 46 | 47 |
| **ex20** | 9 | 9 | 56 | **52** |
| **ex44** | 10 | 4 | 58 | **57** |
| **ex60** | 12 | 3 | 67 | **64** |
| **ex97** | 12 | 3 | 69 | **67** |
| **ex21** | 10 | 10 | 70 | **60** |
| ex33 | 5 | 28 | 77 | 77 |

ex93, ex94 and ex95 (11 and 12 inputs) are not solved yet: they ran on a
sample of the truth table and stopped a few wrong bits short of a correct
circuit.

Sum of AND nodes over the same 35 tasks for each contest team and for us
(ISAK). "Best" counts the tasks where the team has the smallest circuit of all
eight, ties included; "only best" counts the tasks where it beats everyone.

| team | sum of AND | best | only best |
|---|---|---|---|
| **ISAK** | **1214** | **30** | **8** |
| TUW | 1276 | 23 | 3 |
| EPFL | 1277 | 17 | 1 |
| Fudan | 1457 | 8 | 0 |
| UCB | 1472 | 5 | 0 |
| NTU | 1515 | 8 | 0 |
| UFRGS | 1567 | 2 | 0 |
| UCAS | 2014 | 5 | 0 |

The remaining tasks, most of them with 13 to 16 inputs, are not run yet, so
this is not a full contest score. The contest results are from 2022, and newer
tools may do better on some of these functions.

### Small arithmetic blocks

AND counts of the best circuits in [`assets/library/best.lib`](assets/library),
each checked by simulation on the full truth table. ABC numbers come from Yosys
with the default script, `resyn2` with `dch`, and `&deepsyn` for 30 seconds,
best of all runs.

| function | ours | ABC | note |
|---|---|---|---|
| 3x3 multiplier | 31 | 37 | textbook array: 39 |
| 3-bit divider (quotient and remainder) | 29 | 31 | |
| integer square root of 8 bits | 33 | 36 | |
| 4x4 multiplier | 73 | 83 | textbook array: 84 |

The 4x4 multiplier is in [`results/arithmetic`](results/arithmetic) with its
truth table and passes `cec` in ABC. This is not the best known circuit:
Miyasaka et al., *ML-Inspired Logic Synthesis: Improving Multiplier Circuits*
(MLCAD 2025), report a 4x4 multiplier with 69 AND nodes. The table only
compares with our ABC runs.

Proven minimums (SAT, no circuit with one node less exists): full adder 7,
2x2 multiplier 8, 2-bit divider 11, 4-to-1 multiplexer 9.

## How it works

- **Search.** A (1+4) evolution strategy over a CGP genome, 32 independent
  runs on 16 threads. Before the first correct circuit, accuracy comes first
  and the circuit may grow; after it, only correct circuits that are not more
  expensive are accepted.
- **Mutations.** Half of the children get a directed mutation: for a node in
  the cone of a wrong output the program computes which value each input should
  carry on every row and reconnects the input to the existing signal that
  matches it best. After the first solution, half of the children get a
  resubstitution step that replaces a node by an equivalent existing signal on
  the rows where the node is observable. The other children get random
  mutations.
- **Module library.** Repeating subcircuits of the solutions become modules.
  The module stage builds circuits from them, the gate stage flattens them back
  to AND nodes.
- **Fan-out.** When the best cost stops improving, a third of the runs restart
  from copies of the three best circuits with a cone of 8 gates rebuilt at
  random. The broken copies are repaired by SAT or evolve back on their own.
- **Exact SAT between stages.** NPN rewriting of 4-input cuts, resubstitution,
  replacement of 8-node windows by minimum circuits (with satisfiability and
  observability don't-cares), and SAT patches for circuits with a few wrong
  rows. The SAT solver is a CDCL solver in `include/ee_sat.h`.
- **Starting circuit.** Before the first round the task is decomposed.
  Outputs with small input supports get minimum circuits from exact SAT. The
  remaining outputs are then built one at a time on top of the signals that
  already exist (a SAT patch, or a short evolution with library modules), and
  the circuit is compressed after every step. The merged circuit seeds half
  of the runs; the other half start from scratch, which keeps the search
  diverse.
- **Large tables.** Tasks from 11 inputs evolve on a sample of 256 to 2048 rows.
  Every candidate that is correct on the sample is checked on the full table,
  and up to 64 rows where it fails join the sample.

## Requirements

- Windows 10 or 11, a CPU with AVX2.
- Visual Studio 2022 or newer, or Build Tools, with "Desktop development with C++".
- Python 3 available as `py` (generates the IWLS build sources).
- Optional, for verification: [OSS CAD Suite](https://github.com/YosysHQ/oss-cad-suite-build)
  with `yosys-abc`.

## Build

The IWLS 2022 benchmarks are a git submodule, so clone with it:

```powershell
git clone --recurse-submodules https://github.com/eesuck1/prowler-aig.git
cd prowler-aig
powershell -ExecutionPolicy Bypass -File tools\iwls\build.ps1
```

This builds into `build\`:

- `prowler.exe`: the program with the built-in tasks;
- `evo_iwls_fan.exe` and `evo_iwls_small.exe`: builds that read an IWLS truth
  table (4 rounds and a short 2-round build for small tasks);
- `iwls_export.exe`: checks a saved circuit and writes it as AIGER.

The Visual Studio project `genetic.vcxproj` builds `main.c` as well.

## Run

Run from the repository root, the program uses relative paths under `assets\`.

```powershell
build\prowler.exe
```

opens a picker with the module libraries in `assets\library`; Enter starts the
search. Without the picker:

```powershell
$env:EE_TASK = "div3"
build\prowler.exe auto best.lib
```

`EE_TASK` selects a built-in task (`add4`, `mul3`, `div3`, `isqrt8`, `pop8`,
`sqr4`, `sn7485`, `sub4` and others). A third argument gives seed circuits:
one `.bin` dump or several separated by `;`. `EE_SALT` changes all random
seeds, so the same task can be repeated with a different random path.

### IWLS tasks

```powershell
$env:EE_TRUTH = "external\iwls2022\benchmarks\ex51.truth"
build\evo_iwls_fan.exe auto best.lib
```

A queue of tasks runs with

```powershell
powershell -ExecutionPolicy Bypass -File tools\iwls\run_list.ps1 -list tools\iwls\lists\example.txt -name example
```

where the list file holds task names (`ex51`), one per line. Logs and circuits
go to `results\example`, and finished tasks are skipped when the queue is
started again. `tools\iwls\verify.ps1 -name example` exports the best circuit
of every task to AIGER and checks it with ABC.

## Report

A detailed report on the method and the results is in [`report`](report):
[English](report/en/report.pdf) and [Ukrainian](report/uk/report.pdf). It
covers the representation, the mutations, the round structure, module mining,
exact SAT synthesis, sampling with counterexamples, and every result above.

## Layout

| path | content |
|---|---|
| `main.c` | tasks, thread pool, stages, rounds, driver |
| `include/ee_nodes.h`, `ee_netlist.h`, `ee_simd.h` | references, genome, netlists, AVX2 kernels |
| `include/ee_library.h`, `ee_store.h`, `ee_dump.h` | modules, library files, circuit dumps |
| `include/ee_evolve.h` | fitness, mutations, (1+4) evolution |
| `include/ee_mine.h` | cuts, windows, mining, rewriting with modules |
| `include/ee_sat.h`, `ee_local.h`, `ee_rewrite.h`, `ee_resub.h` | SAT solver, patches, windows, NPN rewriting, resubstitution |
| `include/ee_cegis.h`, `ee_decompose.h`, `ee_truthfile.h` | sampled rows and miter, decomposition by outputs, IWLS tables |
| `include/ee_dashboard.h`, `ee_profile.h` | raylib window, sampling profiler and crash report |
| `tools/` | Python helpers: dump viewer, exact synthesis, ABC comparison |
| `tools/iwls/` | build, queue, export and verification scripts |
| `assets/library/` | module libraries; `best.lib` holds the best circuits found |
| `results/` | verified IWLS circuits and queue outputs |

## License

MIT, see [LICENSE](LICENSE). raylib and the IWLS 2022 benchmarks keep their
own licenses.
