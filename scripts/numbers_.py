"""Numbers used by the report and the slides, all read from results/*.csv."""
import pandas as pd
d = pd.read_csv("results/openmp.csv"); m = pd.read_csv("results/mpi.csv"); q = pd.read_csv("results/quality.csv")
G = {"roadNet-CA": "roadNet-CA", "rgg18": "rgg-18", "rand19": "rand-19"}

def o(exp, g, variant, batch=50000, delpct=50, threads=8, k=None):
    r = d[(d.exp == exp) & (d.graph == g) & (d.variant == variant) & (d.batch == batch) & (d.delpct == delpct) & (d.threads == threads)]
    if k: r = r[r.k == k]
    assert len(r) == 1, (exp, g, variant, batch, len(r)); return r.iloc[0]
def p(inp, procs, threads=1, part="bfs"):
    if procs == 1: part = "block"
    r = m[(m.input == inp) & (m.procs == procs) & (m.threads == threads) & (m.partition == part)]
    assert len(r) == 1, (inp, procs, threads, part, len(r)); return r.iloc[0]
def speedup(g, t, dp=50): return o("E1", g, "two_phase", delpct=dp, threads=1).total / o("E1", g, "two_phase", delpct=dp, threads=t).total
def gain(g, b): return o("E2", g, "scratch_bf", b).total / o("E2", g, "two_phase", b).total
def saved(g, b, loc): return 100 * (1 - o("E4", g, f"incremental_solve_{loc}", b).solve / o("E4", g, f"recomputed_solve_{loc}", b).solve)
def rule(g, b): return 100 * (o("E8", g, "two_phase_connected", b)["update"] / o("E8", g, "original_connected", b)["update"] - 1)
def share(g, c): r = o("E4", g, "recomputed_solve_random"); return 100 * r[c] / r.total
def f(x, n=2): return f"{x:.{n}f}"
def pc(x): return f"{x:+.0f}%"
def t(x): return f"{x:.2f}" if x >= 1 else f"{x:.3f}"
stuck = d[d.check == "did_not_terminate"]; nchk = int((d.check == "match").sum() + (m.check == "match").sum())
assert not (d.check == "MISMATCH").any() and (m.check == "match").all()
