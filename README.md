# UPMURPHI_EUROPA

Integration of [UPMurphi](https://github.com/gdellapenna/UPMurphi) (PDDL+ model-checking planner) with [Europa](https://github.com/nasa/europa) (NASA constraint-based planning framework).

---

## What this project does

**UPMurphi** solves PDDL+ planning problems (hybrid systems with continuous dynamics, processes and events) via explicit-state model checking.

**Europa** (PLASMA) is a constraint-based plan database framework from NASA/JPL that supports temporal networks, resource management and flaw-driven search.

**This integration** provides a bridge that:

1. Parses PDDL+ domain and problem files (lightweight structural parser).
2. Invokes UPMurphi to find a plan (or imports a pre-generated plan).
3. Imports the plan into an Europa-compatible **temporal Plan Database**:
   - One *Timeline* per typed object.
   - One *Token* (timed interval) per plan action.
   - Temporal constraints from action timestamps and PDDL+ action schemas.
4. Runs a **Simple Temporal Network (STN) solver** (Bellman-Ford) to validate and tighten time bounds — analogous to Europa's `TemporalSolver`.
5. Outputs the (possibly refined) plan in PDDL+ format.

---

## Directory structure

```
UPMURPHI_EUROPA/
├── upmurphi_src/          # UPMurphi compiler source (gdellapenna/UPMurphi)
├── upmurphi_include/      # UPMurphi runtime headers
├── upmurphi_ex/           # UPMurphi PDDL+ example domains & plans
├── upmurphi_doc/          # UPMurphi documentation
│
├── europa_src/            # Europa PLASMA source (nasa/europa)
├── europa_examples/       # Europa example problems (BlocksWorld, Rover…)
├── europa_config/         # Europa runtime configuration
│
├── integration/           # Integration layer (this project's contribution)
│   ├── include/
│   │   ├── PlanParser.hh           # Parse UPMurphi PDDL+ plan output
│   │   ├── PDDLDomainParser.hh     # Parse PDDL+ domain/problem files
│   │   ├── EuropaPlanDatabase.hh   # Token, Timeline, PlanDatabase, STN solver
│   │   ├── EuropaPlanBuilder.hh    # Convert UPMurphi plan → Europa database
│   │   └── UPMEuropaIntegration.hh # Top-level orchestration interface
│   ├── src/
│   │   ├── PlanParser.cc
│   │   ├── PDDLDomainParser.cc
│   │   ├── EuropaPlanDatabase.cc
│   │   ├── EuropaPlanBuilder.cc
│   │   ├── UPMEuropaIntegration.cc
│   │   └── main.cc                 # CLI driver (upm_europa binary)
│   ├── tests/
│   │   ├── test_plan_parser.cc
│   │   ├── test_temporal_solver.cc
│   │   └── test_integration.cc
│   └── CMakeLists.txt
│
├── CMakeLists.txt          # Top-level build
└── README.md
```

---

## Build

**Requirements:** C++17 compiler (GCC ≥ 9 or Clang ≥ 10), CMake ≥ 3.14.

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j4
```

This produces:
- `build/integration/upm_europa` – the integration CLI tool
- `build/integration/libupm_europa_lib.a` – linkable library
- `build/integration/test_*` – test executables

---

## Usage

### Import-only mode (validate an existing UPMurphi plan)

```bash
./upm_europa \
  --import planetary_lander_problem_plan.pddl \
  --domain  planetary_lander.pddl \
  --problem planetary_lander_problem.pddl \
  --output  refined_plan.pddl \
  --verbose
```

### Full pipeline (invoke UPMurphi then validate)

```bash
./upm_europa \
  --domain  planetary_lander.pddl \
  --problem planetary_lander_problem.pddl \
  --upmc    /path/to/upmc \
  --step    0.1 --mem 512 \
  --output  refined_plan.pddl
```

### Options

| Flag | Default | Description |
|---|---|---|
| `--domain`  | – | PDDL+ domain file |
| `--problem` | – | PDDL+ problem file |
| `--import`  | – | Skip planning; import this plan file |
| `--output`  | derived | Output file for refined plan |
| `--upmc`    | `upmc` | Path to UPMurphi compiler binary |
| `--step`    | `0.1` | Discretisation time step |
| `--mem`     | `1024` | Planner memory limit (MB) |
| `--tl`      | none | Planner time limit (seconds) |
| `--verbose` | off | Print full plan database |
| `--no-fix-time` | off | Allow Europa to shift action starts |

---

## Example output

```
[UPMEuropa] Plan loaded: 3 actions
[UPMEuropa] Building Europa plan database ...
[UPMEuropa] Running Europa TemporalSolver ...
[UPMEuropa] Plan is temporally consistent.

=== UPMurphi + Europa Integration Summary ===
Actions       : 3
Plan duration : 18.002 s
Temporal valid: YES

--- Refined Plan ---
; --Europa-Refined Plan--
0.000: (fullprepare unit1) [3.000]
3.001: (observe2 unit1) [8.000]
11.002: (observe1 unit1) [7.000]
; --Plan duration: 18.002--
```

---

## Running tests

```bash
cd build/integration
ctest --output-on-failure -V
```

All 14 tests across 3 suites should pass:
- `PlanParserTest` – UPMurphi plan file parsing
- `TemporalSolverTest` – STN constraint propagation
- `IntegrationTest` – end-to-end pipeline with real example files

---

## Architecture notes

### EuropaPlanDatabase (STN solver)

The integration implements the core Europa temporal concepts without requiring the full Europa build infrastructure:

- **`TimeVar`** – a `[lb, ub]` interval variable for a token endpoint.
- **`Token`** – a named timed interval with `start`, `end`, `duration` variables and typed parameters. Directly mirrors `EUROPA::PSToken`.
- **`Timeline`** – an ordered list of tokens for one object. Mirrors `EUROPA::PSObject` / timeline.
- **`PlanDatabase`** – the root container. Mirrors `EUROPA::PSEngine` / `PlanDatabase`.
- **`TemporalSolver`** – Bellman-Ford shortest-path on the induced STN, mirrors the Europa `TemporalNetwork` module.

### Constraint encoding

STN edges follow the standard d(u,v) ≤ w semantics:
- `STARTS_AT(t, time)` → `start_t = time` (two edges)
- `MEETS(a, b)` → `end_a = start_b`
- `BEFORE(a, b, gap)` → `start_b - end_a ≥ gap`
- `CONCURRENT_START(a, b)` → `start_a = start_b`

### Linking with the real Europa

When the full Europa library is compiled and available, the integration layer's `EuropaPlanDatabase` class can be replaced by direct calls to `EUROPA::PSEngine`, `EUROPA::PSToken`, and `EUROPA::PSSolver` — the API surface was designed to mirror Europa's public C++ interface.

---

## Credits

- **UPMurphi**: G. Della Penna, B. Intrigila, D. Magazzeni, F. Mercorio (University of L'Aquila / Brescia). License: LGPL-2.1.
- **Europa (PLASMA)**: NASA Ames Research Center / Jet Propulsion Laboratory. License: Apache-2.0.
- **Integration layer**: this repository.
