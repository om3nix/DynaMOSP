"""Figures from results/*.csv into results/fig/. Run from the project folder."""
import os
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt, numpy as np, pandas as pd
os.makedirs("results/fig", exist_ok=True)
plt.rcParams.update({"font.family": "serif", "font.size": 9, "axes.spines.top": False, "axes.spines.right": False,
                     "axes.grid": True, "grid.color": "#e4e4e4", "axes.axisbelow": True, "legend.frameon": False, "savefig.dpi": 220})
NAME = {"roadNet-CA": "roadNet-CA", "rgg18": "rgg-18", "rand19": "rand-19"}; COL = {"roadNet-CA": "#1f5a99", "rgg18": "#d1762a", "rand19": "#3a8f5c"}
MK = {"roadNet-CA": "o", "rgg18": "s", "rand19": "^"}
d = pd.read_csv("results/openmp.csv"); m = pd.read_csv("results/mpi.csv")
W, H = 3.5, 2.4
def save(n): plt.tight_layout(pad=.4); plt.savefig(f"results/fig/{n}.png"); plt.close()

fig, ax = plt.subplots(figsize=(W, H))
for g in NAME:
    q = d[(d.exp == "E1") & (d.graph == g) & (d.variant == "two_phase") & (d.delpct == 50)].sort_values("threads")
    ax.plot(q.threads, q.total.iloc[0] / q.total, marker=MK[g], color=COL[g], label=NAME[g])
ax.plot([1, 4, 8], [1, 4, 8], "--", color="#999", lw=1, label="ideal"); ax.axvline(4, color="#bbb", lw=.8, ls=":"); ax.text(4.12, 7.4, "4 physical cores", fontsize=7, color="#777")
ax.set_xticks([1, 2, 4, 8]); ax.set_xlabel("Threads"); ax.set_ylabel("Speedup"); ax.legend(); save("threads")

fig, ax = plt.subplots(figsize=(W, H))
for g in ("roadNet-CA", "rand19"):
    q = d[(d.exp == "E2") & (d.graph == g)]; p = q.pivot_table(index="batch", columns="variant", values="total")
    ax.plot(p.index, p.scratch_bf / p.two_phase, marker=MK[g], color=COL[g], label=NAME[g])
ax.axhline(1, color="#999", lw=1, ls="--"); ax.set_xscale("log"); ax.set_yscale("log"); ax.set_xlabel("Changed edges"); ax.set_ylabel("Recompute / update time"); ax.legend(); save("gain")

fig, ax = plt.subplots(figsize=(W, H))
q = d[(d.exp == "E4") & (d.batch == 50000) & (d.variant == "recomputed_solve_random")].set_index("graph").loc[list(NAME)]
left = np.zeros(3)
for c, l, col in (("update", "Tree updates", "#1f5a99"), ("combine", "Combine", "#8fb4d9"), ("solve", "Solve", "#d1762a"), ("restore", "Restore weights", "#cfcfcf")):
    v = (100 * q[c] / q.total).values; ax.barh([NAME[g] for g in NAME], v, left=left, color=col, label=l, height=.55); left += v
ax.set_xlabel("Share of update time (%)"); ax.grid(axis="y", visible=False); ax.legend(ncol=2, fontsize=7, loc="lower center", bbox_to_anchor=(.45, 1)); save("steps")

fig, ax = plt.subplots(figsize=(W, H))
for g in NAME:
    for loc, ls in (("random", "-"), ("local", "--")):
        q = d[(d.exp == "E4") & (d.graph == g)]; a = q[q.variant == f"recomputed_solve_{loc}"].set_index("batch").solve; b = q[q.variant == f"incremental_solve_{loc}"].set_index("batch").solve
        ax.plot(a.index, 100 * (1 - b / a), ls, marker=MK[g], color=COL[g], ms=4, label=f"{NAME[g]}, {loc}")
ax.axhline(0, color="#777", lw=1); ax.set_xscale("log"); ax.set_xlabel("Changed edges"); ax.set_ylabel("Solve time removed (%)"); ax.legend(fontsize=6, ncol=3, loc="lower center", bbox_to_anchor=(.42, 1), columnspacing=.8, handlelength=2, handletextpad=.4); save("incremental")

fig, ax = plt.subplots(figsize=(W, H))
INP = {"road50k": ("roadNet-CA", "roadNet-CA"), "rgg50k": ("rgg-18", "rgg18"), "rand50k": ("rand-19", "rand19")}
for i, (l, g) in INP.items():
    q = m[(m.input == i) & (m.threads == 1) & ((m.partition == "bfs") | (m.procs == 1))].drop_duplicates("procs").sort_values("procs")
    ax.plot(q.procs, q.total.iloc[0] / q.total, marker=MK[g], color=COL[g], label=l)
ax.plot([1, 4, 8], [1, 4, 8], "--", color="#999", lw=1, label="ideal"); ax.set_xticks([1, 2, 4, 8]); ax.set_xlabel("MPI processes (1 thread each)"); ax.set_ylabel("Speedup"); ax.legend(); save("mpi_strong")

fig, ax = plt.subplots(figsize=(W, H)); P = [2, 4, 8]
for j, (part, col) in enumerate((("bfs", "#1f5a99"), ("block", "#8fb4d9"), ("hash", "#d1762a"))):
    q = m[(m.input == "road50k") & (m.threads == 1) & (m.partition == part) & (m.procs > 1)].sort_values("procs")
    b = ax.bar(np.arange(3) + .26 * (j - 1), q.total, .25, color=col, label=part)
    for r, c in zip(b, q.cut_pct): ax.text(r.get_x() + r.get_width() / 2, r.get_height(), f"{c:.1f}%", ha="center", va="bottom", fontsize=6)
ax.set_xticks(range(3), P); ax.set_xlabel("MPI processes (label: cut edges)"); ax.set_ylabel("Time (s)"); ax.grid(axis="x", visible=False); ax.legend(ncol=3, loc="lower center", bbox_to_anchor=(.5, 1)); save("partition")
print("figures written")
