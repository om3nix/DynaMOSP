# DynaMOSP: OpenMP and MPI + OpenMP

Course project (Parallel and Distributed Programming), Mohammad Mehran Chaudhary (232433), Muhammad Arham (231599) and Ameer Abdullah (233087).
It implements "Parallel Multi Objective Shortest Path Update Algorithm in Large Dynamic Networks" (Shovan, Khanda, Das, IEEE TPDS 2025) and three extensions.

Report: [docs/DynaMOSP_Report.pdf](docs/DynaMOSP_Report.pdf). Slides: [docs/DynaMOSP_Slides.pptx](docs/DynaMOSP_Slides.pptx).

| File | What it holds |
|---|---|
| `src/graph.hpp` | CSR graph, batches, generators, sequential Dijkstra, exact Pareto sets |
| `src/dynamosp.hpp` | Algorithm 1 (`updateOriginal`), two-phase deletion (`updateSafe`), Algorithm 2 (`combine`, `solveScratch`), incremental solve (`solveIncremental`) |
| `src/bench.cpp` | Correctness tests and experiments E1-E4, E8-E10 |
| `src/mpi_main.cpp` | Partition loader, change routing, ghost exchange, experiments E5-E7 |
| `scripts/run_all.ps1` | Repeats every experiment |
| `scripts/plots.py` | Draws the figures |

## Build and run
Windows: `.\build.ps1` (expects GCC in `tools\mingw64` and the MS-MPI SDK in `tools\msmpisdk`; the MS-MPI runtime must be installed).
Linux: `cmake -B build && cmake --build build` (GCC and Open MPI or MPICH).

    bin/bench test                     # Gate 1: every distance array against Dijkstra
    bin/bench quality                  # share of Pareto-optimal paths
    bin/bench E4 rand19 8              # one experiment: name, graph, threads
    bin/bench prep rgg17 2 10000 50 1 work/demo      # graph, k, changes, % deletions, cuts, output
    mpiexec -n 4 bin/mpi_dynamosp work/demo block 2 3   # input, partition, threads, repeats (checks Gate 2)

Graphs: `rggN` and `randN` are generated with 2^N vertices. `roadNet-CA` comes from SNAP:
`python scripts/prepare.py data/roadNet-CA.txt.gz data/roadNet-CA.bin`.
