# Shell search for PASSAGE

A deterministic CPU planner for the [PASSAGE elevation task](https://thalesgroup.github.io/passage/benchmark/candidate-registration/). It finds a minimum-cost route on a directed eight-neighbour grid using reverse search and a lower bound on the elevation surcharge.

| Package | Value |
| --- | --- |
| Identity | `cyanseek-shell-search@1.0.0` |
| Manifest | [candidate.json](candidate.json) · `426f3b3ccb2580cc15b231062f9d7947fc5642a72b4463890c431c8c5c52a26b` |
| Task | [PASSAGE v1.0](https://huggingface.co/datasets/thalesgroup/passage/tree/c09cc5a21a55a93e7c09d47368d5f5bf75cb8fae), 256 × 256, elevation weight 62.4 |
| Runtime | Python 3.12, C++17, CPU, float64, 5,000 ms per request |
| Family | Classical, no training or seed |

## Check the package

Start in this directory on Linux with a C++17 compiler and an active Python 3.12 environment containing the [PASSAGE 1.0.0 core](https://github.com/ThalesGroup/passage/tree/57065b79b1e4fdabe616cef9cf01e45dcac4d503).

```sh
g++ -O3 -std=c++17 -ffp-contract=off -fno-fast-math -fPIC -shared search.cpp -o search.so
python -m unittest -v test_planner
passage-eval candidate validate candidate.json
```

The tests use a forward Dijkstra oracle and generated grids. They cover both search directions for all 128 obstacle masks with two fixed endpoints on a 3 × 3 grid, a diagonal gap, constant terrain, unreachable goals and budget limits.

## Build the CPU image

Set `PASSAGE_SRC` to an absolute path to the same approved 1.0.0 source checkout. Build on the target architecture with an empty wheelhouse. The lock includes Linux wheels for x86-64 and AArch64. The local validation used x86-64.

```sh
mkdir wheelhouse
python -m pip download --require-hashes --only-binary=:all: --no-deps -r runtime.lock -d wheelhouse
python -m pip wheel --no-deps --wheel-dir wheelhouse "${PASSAGE_SRC:?Set PASSAGE_SRC}"
docker build --network=none -t passage-shell-search:1.0.0 -f Containerfile .
```

The image supplies the common PASSAGE worker and the compiled search library. The runner mounts the manifest and declared artifacts under `/candidate`. Follow the [official local check](https://thalesgroup.github.io/passage/benchmark/candidate-registration/#step-2-check-it-locally) using this directory as the package, the image above and `--device cpu`. Keep the scoring references on the host.

## How the search works

[planner.py](planner.py) converts the arrays, checks the budget and returns the ordered route and work counters. [search.cpp](search.cpp) normalizes elevation over the entire scene, including blocked cells. Each forward move pays the cost of entering its destination. Starting at the goal and traversing edges in reverse makes that price depend on the cell being left.

For each Chebyshev distance $r$ from the start, let $m_r$ be the smallest normalized elevation of a free cell at that distance. A reverse path beginning at distance $R$ must leave each shell from $R$ down to 1 at least once. Use the potential

$$h(R) = 30 \cdot 62.4 \sum_{r=1}^{R} m_r.$$

For an unreachable shell with no free cells, the implementation uses 1. A move can decrease the radius by at most one. Hence the potential drop on any move is at most its elevation surcharge. The reduced edge cost is at least 30, and at most $30 \sqrt{2} \cdot 63.4 + 30 \cdot 62.4$. This permits 256 circular buckets of width 29.5. A relaxation always advances to a later bucket before the ring wraps. Bucket membership only selects the processing order. Distances retain full float64 precision, including when two entries in a bucket have different costs.

## Data use and local validation

The planner uses elevation, obstacles, endpoints and the request parameters. It has no learned weights, accelerator exports or fallback. Search variants were selected on the calibration split. The preparation tool used one training record to populate its scale field. The planner receives neither that scale nor any supervision. Public leaderboard aggregates were consulted for context. No test scenes, labels, routes or per-scene test results were used.

The [local validation row](validation-row.json) covers 1,024 validation scenes under `pilot-validation-r256/v1`. The 1.0.0 rootless OCI runner completed with 1,024 successful requests. Host scoring reported zero median and 90th-percentile cost regret, zero obstacle violations, zero path ASSD and zero 95th-percentile Hausdorff distance. Median and 95th-percentile latency were 1.278 and 2.679 ms on the local Linux x86-64 CPU under WSL. Podman provided image build and export for this check. Official test measurements on the edge targets require evaluation by Thales.

See the [evaluation permission](LICENSE) and [third-party notices](NOTICE.md).
