import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
from PIL import Image
import os

charts_dir = "results/charts"
os.makedirs(charts_dir, exist_ok=True)

df_lap = pd.read_csv("results/benchmark_results.csv")
df_srv32 = pd.read_csv("results/dijkstra_32t_results.csv")
df_srv8 = pd.read_csv("results/dijkstra_8t_results.csv")

imb_lap = pd.read_csv("results/thread_imbalance.csv")
imb_srv32 = pd.read_csv("results/dijkstra_32t_imbalance.csv")
imb_srv8 = pd.read_csv("results/dijkstra_8t_imbalance.csv")

plt.rcParams.update({
    "font.size": 10,
    "axes.titlesize": 12,
    "axes.titleweight": "bold",
    "axes.grid": True,
    "grid.alpha": 0.3
})

def plot_hw_dashboard(df_srv, srv_threads, srv_label, x_ticks, title_suffix, out_filename, show_quota_line=False):
    fig, axes = plt.subplots(2, 2, figsize=(16, 11))
    fig.suptitle(f"4K Ray Tracer Benchmark: Laptop (i7-10510U) vs. {title_suffix}",
                 fontsize=15, fontweight="bold", y=0.98)

    # Panel 1: Strong Scaling Speedup
    ax1 = axes[0, 0]
    ss_lap = df_lap[(df_lap["Experiment"] == "StrongScaling") & (df_lap["Method"] == "DynamicTiles")]
    ss_srv = df_srv[(df_srv["Experiment"] == "StrongScaling") & (df_srv["Method"] == "DynamicTiles")]

    ax1.plot(x_ticks, x_ticks, "k--", alpha=0.4, linewidth=1.5, label="Ideal Linear Scaling (y = x)")
    ax1.plot(ss_srv["Parameter"], ss_srv["Speedup"], "o-", color="#1f77b4", linewidth=2.5, markersize=8, label=srv_label)
    ax1.plot(ss_lap["Parameter"], ss_lap["Speedup"], "s-", color="#ff7f0e", linewidth=2.5, markersize=8, label="Laptop i7-10510U (4C / 8T)")

    if show_quota_line:
        ax1.axvline(x=8, color="#d62728", linestyle=":", linewidth=1.8, label="8-CPU Slurm Cgroups Quota")

    ax1.set_title("1. Strong Scaling: Speedup vs. Ideal Linear")
    ax1.set_xlabel("Number of Software Threads")
    ax1.set_ylabel("Speedup (T_seq / T_parallel)")
    ax1.set_xticks(x_ticks)
    ax1.set_ylim(0, max(x_ticks) * 0.45 if max(x_ticks) > 8 else 10)
    ax1.legend(loc="upper left")

    # Panel 2: Parallel Efficiency (%)
    ax2 = axes[0, 1]
    ax2.axhline(y=100, color="k", linestyle="--", alpha=0.4, label="100% Ideal Efficiency")
    ax2.plot(ss_srv["Parameter"], (ss_srv["Speedup"] / ss_srv["Parameter"]) * 100, "o-", color="#1f77b4", linewidth=2.5, markersize=8, label=srv_label)
    ax2.plot(ss_lap["Parameter"], (ss_lap["Speedup"] / ss_lap["Parameter"]) * 100, "s-", color="#ff7f0e", linewidth=2.5, markersize=8, label="Laptop i7-10510U (4C / 8T)")

    ax2.set_title("2. Parallel Efficiency (%) Across Thread Counts")
    ax2.set_xlabel("Number of Software Threads")
    ax2.set_ylabel("Parallel Efficiency (%)")
    ax2.set_xticks(x_ticks)
    ax2.set_ylim(0, 115)
    ax2.legend()

    # Panel 3: Head-to-Head Render Time
    ax3 = axes[1, 0]
    methods = ["StaticCyclicPixels", "StaticCyclicTiles", "DynamicTiles"]
    labels = ["Static Cyclic\nPixels", "Static Cyclic\nTiles (32x32)", "Dynamic Atomic\nTiles (32x32)"]

    lap_times = [df_lap[(df_lap["Experiment"] == "StrongScaling") & (df_lap["Parameter"] == 8) & (df_lap["Method"] == m)]["Time_s"].values[0] for m in methods]
    srv_times = [df_srv[(df_srv["Experiment"] == "StrongScaling") & (df_srv["Parameter"] == srv_threads) & (df_srv["Method"] == m)]["Time_s"].values[0] for m in methods]

    x = np.arange(len(labels))
    width = 0.35
    r1 = ax3.bar(x - width/2, lap_times, width, label="Laptop i7-10510U (8T)", color="#ff7f0e")
    r2 = ax3.bar(x + width/2, srv_times, width, label=srv_label, color="#1f77b4")

    ax3.set_title("3. Head-to-Head Render Time (4K Scene - Lower is Better)")
    ax3.set_ylabel("Execution Time (seconds)")
    ax3.set_xticks(x)
    ax3.set_xticklabels(labels)
    ax3.set_ylim(0, max(lap_times) * 1.2)
    ax3.legend()

    for rects in [r1, r2]:
        for rect in rects:
            h = rect.get_height()
            ax3.annotate(f"{h:.3f}s", xy=(rect.get_x() + rect.get_width()/2, h),
                         xytext=(0, 3), textcoords="offset points", ha="center", va="bottom", fontweight="bold")

    # Panel 4: Tile Size Sensitivity
    ax4 = axes[1, 1]
    for df_cur, prefix, color in [(df_lap, "Laptop (8T)", "#ff7f0e"), (df_srv, f"UniTO i9 ({srv_threads}T)", "#1f77b4")]:
        ts = df_cur[df_cur["Experiment"] == "TileSweep"]
        st = ts[ts["Method"] == "StaticCyclicTiles"]
        dy = ts[ts["Method"] == "DynamicTiles"]
        ax4.plot(st["Parameter"], st["Time_s"], "s--", color=color, alpha=0.6, linewidth=1.8, label=f"{prefix} - Static Tiles")
        ax4.plot(dy["Parameter"], dy["Time_s"], "^-", color=color, linewidth=2.5, markersize=7, label=f"{prefix} - Dynamic Tiles")

    ax4.set_title("4. Tile Size Sensitivity: Static vs. Dynamic Scheduling")
    ax4.set_xlabel("Tile Size (NxN pixels)")
    ax4.set_ylabel("Execution Time (seconds)")
    ax4.set_xscale("log", base=2)
    ax4.set_xticks([8, 16, 32, 64, 128])
    ax4.get_xaxis().set_major_formatter(plt.ScalarFormatter())
    ax4.legend(ncol=2, fontsize=8.5)

    plt.tight_layout(rect=[0, 0, 1, 0.95])
    plt.savefig(f"{charts_dir}/{out_filename}", dpi=300)
    print(f"Saved: {charts_dir}/{out_filename}")

def plot_imbalance_dashboard(df_srv_imb, srv_title, main_title, out_filename):
    fig, axes = plt.subplots(2, 3, figsize=(18, 9))
    fig.suptitle(main_title, fontsize=15, fontweight="bold", y=0.98)

    datasets = [(imb_lap, "Laptop i7-10510U (8 Threads)"), (df_srv_imb, srv_title)]
    method_titles = [
        ("StaticCyclicPixels", "Static Cyclic Pixels"),
        ("StaticCyclicTiles", "Static Cyclic Tiles (128x128)"),
        ("DynamicTiles", "Dynamic Atomic Tiles (128x128)")
    ]

    for row_idx, (df_imb, hw_label) in enumerate(datasets):
        for col_idx, (m_key, m_title) in enumerate(method_titles):
            ax = axes[row_idx, col_idx]
            sub = df_imb[df_imb["Method"] == m_key].sort_values("ThreadID")
            tids = sub["ThreadID"]
            active = sub["Active_ms"]
            idle = sub["Idle_ms"]

            ax.bar(tids, active, color="#2ca02c", alpha=0.85, label="Active Work (ms)")
            ax.bar(tids, idle, bottom=active, color="#d62728", alpha=0.85, label="Idle / Wait Time (ms)")

            ax.set_title(f"{hw_label}\n{m_title}", fontsize=11)
            ax.set_xlabel("Thread ID")
            if col_idx == 0:
                ax.set_ylabel("Time (ms)")
            if row_idx == 0 and col_idx == 0:
                ax.legend(loc="upper right")

    plt.tight_layout(rect=[0, 0, 1, 0.94])
    plt.savefig(f"{charts_dir}/{out_filename}", dpi=300)
    print(f"Saved: {charts_dir}/{out_filename}")

# Set 1: Initial Unbounded Run (Laptop 8T vs UniTO Server 32T)
plot_hw_dashboard(df_srv32, 32, "UniTO i9-14900 (Unbounded 32T)", [1, 2, 4, 8, 16, 24, 32],
                  "UniTO Dijkstra (Unbounded hardware_concurrency=32)", "1_initial_hardware_comparison_32t.png", show_quota_line=True)
plot_imbalance_dashboard(imb_srv32, "UniTO Dijkstra i9-14900 (32 Threads - Oversubscribed)",
                         "Phase 1: Per-Thread Workload Imbalance (Unbounded 32T Oversubscription)", "2_initial_imbalance_32t.png")

# Set 2: Quota-Matched Corrected Run (Laptop 8T vs UniTO Server 8T)
plot_hw_dashboard(df_srv8, 8, "UniTO i9-14900 (Quota-Matched 8T)", [1, 2, 4, 8],
                  "UniTO Dijkstra (Quota-Matched 8 P-Cores)", "3_corrected_hardware_comparison_8t.png", show_quota_line=False)
plot_imbalance_dashboard(imb_srv8, "UniTO Dijkstra i9-14900 (8 Threads - 1:1 Core Mapping)",
                         "Phase 2: True Algorithmic Workload Imbalance (Quota-Matched 8T)", "4_corrected_imbalance_8t.png")

for name in ["scene_4k", "map_static_tiles", "map_dynamic_tiles", "dijkstra_map_dynamic"]:
    ppm_path = f"results/{name}.ppm"
    if os.path.exists(ppm_path):
        Image.open(ppm_path).save(f"{charts_dir}/{name}.png", optimize=True)
        print(f"Converted PNG: {charts_dir}/{name}.png")
