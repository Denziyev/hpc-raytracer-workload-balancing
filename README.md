# Workload Balancing in a Multithreaded 4K Ray Tracer

A C++17 ray tracer written from scratch (no external libraries) and used as a testbed for **parallel
scheduling strategies**. The same 4K image is rendered with three ways of distributing pixels across
`std::thread` workers, and the strategies are compared on a laptop and on the University of Turin's
**Dijkstra** HPC server: speedup, parallel efficiency, tile-size sensitivity and per-thread load
imbalance.

![Rendered 4K scene](results/charts/scene_4k.png)
<sub>The benchmark scene at 3840 × 2400: four reflective spheres on a checkered ground plane, with hard shadows, up to 3 reflection bounces and 2 × 2 supersampling.</sub>

---

## Key findings

- **The server's thread count was a trap.** On Dijkstra, `std::thread::hardware_concurrency()` reports **32**,
  but the Slurm job's cgroup quota allowed only **8 CPUs**. Speedup therefore **plateaued at ≈ 8×** for 16, 24 and
  32 threads, and parallel efficiency fell to ≈ 25 % at 32 threads. The extra threads only added time-slicing.
- **Oversubscription is where dynamic scheduling pays off.** With 32 threads on 8 CPUs, per-thread load
  imbalance was **24 % (static pixels) and 35 % (static tiles)** but only **6 %** with dynamic tiles. Dynamic
  scheduling was the fastest method at every oversubscribed thread count.
- **With threads matched to the quota (8 threads on 8 CPUs), all strategies scale almost linearly**:
  7.3–8.0× speedup with ≈ 100 % efficiency. Dynamic tiles remain best (**7.97×**), but the margin is small
  (≈ 7–9 %) because this scene's cost is fairly uniform across the image.
- **The laptop (i7-10510U, 4 cores / 8 hardware threads) reaches only 4.46×** with 8 threads (≈ 56 % efficiency).
  Above 4 threads it relies on Hyper-Threading, which does not double throughput for compute-bound work.
- **Tile size (8–128 px) has little effect** for this scene. On the laptop, dynamic tile times vary by about 1 %
  across all sizes, and in the 32-thread server run by about 6 %, with the smallest tiles being slightly slower.

---

## 1. Problem

Ray tracing is *embarrassingly parallel*: each pixel can be computed independently. Pixels are **not equally
expensive**, though. A pixel that sees the sky costs one ray test, while a pixel on a reflective sphere spawns shadow
and reflection rays. If work is split naively, some threads finish early and sit idle while others are still
working. This project asks:

> How much does the work-distribution strategy matter, and does the answer change with hardware and resource limits?

## 2. The renderer

| Component | Details |
|---|---|
| Resolution | 3840 × 2400 (≈ 9.2 M pixels, ≈ 36.9 M primary rays) |
| Geometry | 4 spheres + infinite checkered ground plane |
| Shading | Ambient + Lambertian diffuse, hard shadows (shadow ray per hit) |
| Reflections | Recursive, up to depth 3, per-material reflectivity |
| Anti-aliasing | 2 × 2 regular supersampling per pixel |
| Precision | `double` |
| Parallelism | `std::thread`, `std::atomic` (C++17), no OpenMP/TBB |

All code is header-based in [`src/`](src): the renderer and the three schedulers live in
[`raytracer.hpp`](src/raytracer.hpp), image verification and PPM export in
[`exporter.hpp`](src/exporter.hpp), and the benchmark driver in [`main.cpp`](src/main.cpp).

## 3. Scheduling strategies

| # | Strategy | How work is assigned | Expected behaviour |
|---|---|---|---|
| 1 | **Static Cyclic Pixels** | Thread `t` renders pixels `t, t+N, t+2N, …` | Fine-grained, good statistical balance, poor cache locality |
| 2 | **Static Cyclic Tiles** | Image split into square tiles; thread `t` renders tiles `t, t+N, …` | Better locality; balance depends on how expensive tiles are distributed |
| 3 | **Dynamic Atomic Tiles** | Threads repeatedly grab the next tile from a shared `std::atomic<int>` counter (`fetch_add`) | Self-balancing: fast threads simply take more tiles |

The program also records, for every pixel, **which thread rendered it**. These thread-ownership maps show the
difference between the two tile strategies (64 × 64 tiles, laptop, 8 threads, one colour per thread):

| Static cyclic tiles | Dynamic atomic tiles |
|---|---|
| ![Static tile ownership](results/charts/map_static_tiles.png) | ![Dynamic tile ownership](results/charts/map_dynamic_tiles.png) |
| A fixed, perfectly regular diagonal pattern: the assignment is decided before rendering starts. | An irregular pattern: tiles go to whichever thread is free, so the assignment adapts to the actual cost of each tile. |

The same dynamic map, rendered on the Dijkstra server:

![Dynamic tile ownership on Dijkstra](results/charts/dijkstra_map_dynamic.png)

<sub>The map palette has 8 colours (`thread_id % 8`), so when more than 8 threads are used, threads 8 apart share a colour.</sub>

## 4. Experimental setup

| | Laptop | UniTO Dijkstra server |
|---|---|---|
| CPU | Intel Core i7-10510U (4 cores / 8 threads) | Intel Core i9-14900 (`hardware_concurrency() = 32`) |
| Resource limit | none | Slurm job, cgroup quota of **8 CPUs** |
| Runs | 1 run | Run 1: thread counts up to 32 · Run 2: thread counts up to 8 |

**What is measured** ([`main.cpp`](src/main.cpp)):

1. **Sequential baseline:** single-threaded render, used as `T_seq` for all speedups.
2. **Correctness:** every parallel image is compared with the sequential one (tolerance `1e-5` per channel).
3. **Strong scaling:** threads ∈ {1, 2, 4, 8, 16, 24, 32} (up to the reported core count), tile size 32.
4. **Tile-size sweep:** tile ∈ {8, 16, 32, 64, 128} at the maximum thread count.
5. **Per-thread imbalance:** each thread's wall-clock time from its start to its finish (`Active_ms`) and the gap
   to the slowest thread (`Idle_ms = max − active`), with 128 × 128 tiles.

Derived metrics: speedup `S = T_seq / T_par`, efficiency `E = S / threads`, and imbalance `λ = max / mean − 1`
over per-thread times.

## 5. Results

The investigation went through two phases. The first run on the server produced a surprising scaling curve.
Explaining it led to the second, corrected run.

### Phase 1: unbounded run (32 threads requested on an 8-CPU quota)

![Phase 1: laptop vs Dijkstra, 32 threads](results/charts/1_initial_hardware_comparison_32t.png)

**Panel 1, strong scaling.** The server tracks ideal scaling up to 8 threads (**8.03×**), then becomes a flat line:
8.02×, 8.02× and 8.03× at 16, 24 and 32 threads. A CPU with 32 hardware threads should keep scaling, so the limit
had to come from elsewhere: the **Slurm cgroup quota of 8 CPUs** (red dotted line). The process saw 32 logical CPUs
but could only run on 8.

**Panel 2, efficiency.** As a consequence, server efficiency falls from ≈ 100 % at 8 threads to **50 %, 33 % and
25 %** at 16, 24 and 32 threads. The laptop drops to ≈ 57 % already at 4 threads.

**Panel 3, render time with all threads.** Dijkstra (32T): 0.233 s (static pixels), 0.218 s (static tiles),
**0.212 s** (dynamic tiles). Laptop (8T): 0.566 s, 0.530 s, **0.429 s**.

**Panel 4, tile size.** The curves are nearly flat. Dynamic tiles are faster than static tiles at every tile size,
except 8 px on the server, where the two are equal (0.225 s).

![Phase 1: per-thread imbalance, 32 threads](results/charts/2_initial_imbalance_32t.png)

The per-thread view explains the difference. With 32 threads competing for 8 CPUs, the OS time-slices them, so some
threads run almost uninterrupted and finish early, while others are repeatedly pre-empted:

| Dijkstra, 32 threads | min / max thread time | Imbalance λ |
|---|---|---|
| Static Cyclic Pixels | 56 / 218 ms | **23.7 %** |
| Static Cyclic Tiles (128 px) | 42 / 214 ms | **35.3 %** |
| Dynamic Atomic Tiles (128 px) | 183 / 210 ms | **6.2 %** |

> Note: `Active_ms` is wall-clock time, so under oversubscription it includes time spent pre-empted.
> The large static imbalance here comes from **OS scheduling**, not from the scene itself.
> Dynamic tiles absorb it because a thread that gets less CPU time simply takes fewer tiles.

### Phase 2: quota-matched run (8 threads on 8 CPUs)

To separate the algorithm from the resource limit, the server benchmark was repeated with at most 8 threads.

![Phase 2: laptop vs Dijkstra, 8 threads](results/charts/3_corrected_hardware_comparison_8t.png)

**Panels 1–2.** With one thread per available CPU, the server scales **almost perfectly**: 2.01×, 4.01× and
**7.97×** at 2, 4 and 8 threads, with efficiency ≈ 100 % throughout. The laptop stays at 4.46× (56 %).

**Panel 3.** At 8 threads: static pixels 0.652 s, static tiles 0.663 s, **dynamic tiles 0.608 s**.

> ⚠️ Absolute times from this run are **not comparable** with Phase 1 or with the laptop. The sequential baseline in
> this run was 4.85 s, versus 1.70 s in Phase 1 on the same server (and 1.92 s on the laptop). The allocation
> evidently ran under different conditions (node, core type or clock). Speedups within each run are still valid,
> because they use that run's own baseline. This is why the laptop looks faster than the server in Panel 3.

**Panel 4.** The spike for static 32 × 32 tiles (**1.25 s**, about 2× its neighbours) is a single-run outlier
(see *Limitations*). Dynamic tiles stay between 0.61 and 0.72 s. In this run they were actually slower than static
tiles with small tiles (8 and 16 px). Whether that is noise or a real cost of many small atomic grabs would
need repeated measurements to decide.

![Phase 2: per-thread imbalance, 8 threads](results/charts/4_corrected_imbalance_8t.png)

Without oversubscription, the remaining imbalance is the **algorithmic** imbalance from uneven pixel costs.
For this scene, it is small:

| 8 threads, 128 px tiles | Laptop λ | Dijkstra λ |
|---|---|---|
| Static Cyclic Pixels | 3.9 % | 0.7 % |
| Static Cyclic Tiles | 2.4 % | 2.3 % |
| Dynamic Atomic Tiles | **0.3 %** | **0.5 %** |

Static tiles show the most imbalance because a 128 px tile is a large block: one tile containing reflective spheres
costs much more than one containing only sky. Dynamic scheduling brings imbalance down to below 1 % on both machines.

### Summary table (8 threads, tile 32)

| Machine / run | T_seq | Static Pixels | Static Tiles | Dynamic Tiles |
|---|---|---|---|---|
| Laptop i7-10510U | 1.92 s | 3.39× | 3.62× | **4.46×** |
| Dijkstra, Phase 1 run | 1.70 s | 7.57× | 7.72× | **8.03×** |
| Dijkstra, Phase 2 run | 4.85 s | 7.43× | 7.32× | **7.97×** |

## 6. Discussion

1. **Check the resources you actually have.** `hardware_concurrency()` reports logical CPUs on the machine, not the
   CPUs your job is allowed to use. On a shared cluster, the cgroup or Slurm allocation determines that number.
   Using more threads than that only adds context switching.
2. **Dynamic scheduling is the most robust choice.** In the strong-scaling runs (32 px tiles) it was the fastest
   method at 8 threads on every machine, and under oversubscription it was clearly better. Its cost, one atomic
   `fetch_add` per tile, is small next to rendering a tile, although very small tiles may start to show it (Phase 2, Panel 4).
3. **For a uniform workload, simple static scheduling is already close to optimal on dedicated cores.** On the
   server, with one thread per CPU, the gain from dynamic scheduling was only ≈ 4–9 %. On the laptop it was larger
   (≈ 20 %), probably because Hyper-Threaded threads share cores and run at unequal speeds, which a static split
   cannot adapt to. A more uneven scene would make the differences larger everywhere.
4. **Laptop scaling is limited by hardware.** Four physical cores with Hyper-Threading cannot deliver 8× on
   compute-bound code. The drop at 4 threads also likely reflects lower all-core turbo clocks on a mobile CPU.
   This was not measured directly.

## 7. Limitations and next steps

These are known weaknesses of the current version, listed so that the results are read in the right context:

- **Single runs.** Each configuration was measured once, with no warm-up or repetitions. Outliers such as the
  1.25 s point above cannot be separated from noise. *Next:* 5–10 repetitions, report median ± spread, error bars.
- **Verification can miss errors.** The output buffer `img_par` is reused across methods without being cleared, so a
  scheduler that skipped some pixels could still pass the check using the previous method's values. *Next:* reset
  the buffer (e.g. to NaN) before each method.
- **Fairly uniform scene.** Algorithmic imbalance is small, which limits how much the strategies can differ.
  *Next:* an intentionally uneven scene, for example many reflective spheres in one corner, plus a **static block**
  (contiguous rows per thread) baseline, which is where real imbalance shows up.
- **Different run conditions.** The two server runs have very different baselines, and the build flags and exact
  node or core types were not recorded. *Next:* log compiler flags, `lscpu` and the Slurm allocation with every run,
  and include the job script.
- **Hard-coded parameters.** Resolution, thread counts and tile sizes are compiled in, and the thread count comes from
  `hardware_concurrency()`. *Next:* command-line arguments, defaulting to the CPUs actually available.
- **More comparisons.** OpenMP `schedule(static | dynamic | guided)`, a false-sharing analysis of cyclic pixel
  distribution, and an MPI version across several nodes.

## 8. Build and run

**Requirements:** a C++17 compiler with thread support, plus Python 3 with `pandas`, `matplotlib`, `numpy` and
`Pillow` for the plots.

```bash
g++ -O3 -std=c++17 -pthread src/main.cpp -o raytracer
./raytracer
```

The program prints timings and verification results, then writes these files to `results/`:

- `scene_4k.ppm`, `map_static_tiles.ppm`, `map_dynamic_tiles.ppm`: images (PPM files are git-ignored)
- `benchmark_results.csv`: strong-scaling and tile-sweep timings
- `thread_imbalance.csv`: per-thread times

> The compiler flags used for the published results were not recorded. `-O3` is a recommended default.

To regenerate the charts (they expect the server CSVs described below to be present):

```bash
python3 scripts/plot_results.py
```

### Result files

| File | Source | Content |
|---|---|---|
| [`results/benchmark_results.csv`](results/benchmark_results.csv) | Laptop | Strong scaling (1–8 threads) and tile sweep |
| [`results/thread_imbalance.csv`](results/thread_imbalance.csv) | Laptop | Per-thread times, 8 threads |
| [`results/dijkstra_32t_results.csv`](results/dijkstra_32t_results.csv) | Dijkstra, Phase 1 | Strong scaling (1–32 threads) and tile sweep |
| [`results/dijkstra_32t_imbalance.csv`](results/dijkstra_32t_imbalance.csv) | Dijkstra, Phase 1 | Per-thread times, 32 threads |
| [`results/dijkstra_8t_results.csv`](results/dijkstra_8t_results.csv) | Dijkstra, Phase 2 | Strong scaling (1–8 threads) and tile sweep |
| [`results/dijkstra_8t_imbalance.csv`](results/dijkstra_8t_imbalance.csv) | Dijkstra, Phase 2 | Per-thread times, 8 threads |
| [`results/charts/`](results/charts) | Generated | All figures shown in this README |

**CSV formats**

- `*_results.csv`: `Experiment, Parameter, Method, Time_s, Speedup`. `Experiment` is `StrongScaling` (Parameter =
  threads) or `TileSweep` (Parameter = tile size in pixels).
- `*_imbalance.csv`: `Method, ThreadID, Active_ms, Idle_ms`.

## Repository structure

```
.
├── src/
│   ├── main.cpp          # benchmark driver: timing, CSV logging, image export
│   ├── raytracer.hpp     # geometry, shading, and the three schedulers
│   └── exporter.hpp      # image verification and PPM export
├── scripts/
│   └── plot_results.py   # builds all charts from the CSV files
└── results/
    ├── *.csv             # raw measurements (laptop + Dijkstra)
    └── charts/           # figures used in this README
```

---

*Author: Ilkin Danziyev, MSc Artificial Intelligence & HPC Technologies, University of Turin.*
