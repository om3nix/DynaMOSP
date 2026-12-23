// DynaMOSP: Algorithm 1 (SOSP update) and Algorithm 2 (MOSP update) with the
// disconnection-safe deletion rule and the incremental final step.
// Every routine takes a communicator policy, so the OpenMP and the MPI + OpenMP
// versions run the same code.
#pragma once
#include "graph.hpp"

struct NoComm {  // shared memory: nothing to exchange
    void exchange(std::vector<int>&, std::vector<i64>&) {}
    i64 sum(i64 x) { return x; }
};

struct Tree { std::vector<i64> dist; std::vector<int> par; };  // par = id of the parent edge, -1 if none
struct Stats { i64 rounds = 0, touched = 0, invalidated = 0; bool converged = true; };

inline i64 load(const i64& x) { i64 r;
#pragma omp atomic read
    r = x;
    return r; }
inline void store(i64& x, i64 v) {
#pragma omp atomic write
    x = v; }

struct Work {  // scratch space reused by all rounds
    std::vector<uint8_t> mark; std::vector<std::vector<int>> buf;
    void init(int n) { if ((int)mark.size() < n) mark.assign(n, 0); if ((int)buf.size() < omp_get_max_threads()) buf.resize(omp_get_max_threads()); }
    void gather(std::vector<int>& out) { for (auto& b : buf) { out.insert(out.end(), b.begin(), b.end()); b.clear(); } }
    bool claim(int v) { uint8_t old;
#pragma omp atomic capture
        { old = mark[v]; mark[v] = 1; }
        return !old; }
};
constexpr int GRAIN = 256;  // smaller loops run on one thread

// v picks its best parent among its in-neighbours. Returns true if its distance changed.
inline bool reselect(const Graph& g, int obj, Tree& T, int v) {
    i64 best = INF; int be = -1; const int cur = T.par[v];
    g.forIn(v, obj, [&](int e, int u, int w) {
        i64 d = load(T.dist[u]);
        if (d < INF && (d + w < best || (d + w == best && e == cur))) { best = d + w; be = e; }
    });
    bool changed = best != T.dist[v];
    if (changed) store(T.dist[v], best);
    T.par[v] = be;
    return changed;
}

// Step 2: repeat {out-neighbours of affected vertices re-select their parent} until nothing changes.
template <class C>
void propagate(const Graph& g, int obj, Tree& T, int s, std::vector<int>& F, C& comm, Work& wk, Stats& st, double limit = 1e18) {
    std::vector<int> cand; const double t0 = wtime();
    while (comm.sum((i64)F.size()) > 0) {
        if (wtime() - t0 > limit) { st.converged = false; break; }
        st.rounds++;
        comm.exchange(F, T.dist);
#pragma omp parallel for schedule(dynamic, 64) if ((int)F.size() > GRAIN)
        for (int j = 0; j < (int)F.size(); ++j) {
            auto& b = wk.buf[omp_get_thread_num()];
            g.forOut(F[j], [&](int v, int) { if (v != s && wk.claim(v)) b.push_back(v); });
        }
        cand.clear(); wk.gather(cand); F.clear(); st.touched += (i64)cand.size();
#pragma omp parallel for schedule(dynamic, 64) if ((int)cand.size() > GRAIN)
        for (int j = 0; j < (int)cand.size(); ++j) {
            int v = cand[j]; wk.mark[v] = 0;
            if (reselect(g, obj, T, v)) wk.buf[omp_get_thread_num()].push_back(v);
        }
        wk.gather(F);
    }
}

// Shortest path tree from scratch: the same frontier Bellman-Ford started at s (s = -1 on ranks that do not own it).
template <class C> Stats solveScratch(const Graph& g, int obj, Tree& T, int s, C& comm, Work& wk) {
    wk.init(g.n); T.dist.assign(g.n, INF); T.par.assign(g.nOwn, -1);
    Stats st; std::vector<int> F;
    if (s >= 0) { T.dist[s] = 0; F.push_back(s); }
    propagate(g, obj, T, s, F, comm, wk, st);
    return st;
}

// Extension 2. Phase 1 sets the roots and all their tree descendants to infinity, level by
// level. Phase 2 lets them, and the vertices in cand, reconnect and then propagates.
template <class C>
Stats safeUpdate(const Graph& g, int obj, Tree& T, int s, std::vector<int> roots, const std::vector<int>& cand, C& comm, Work& wk) {
    Stats st;
    for (int v : roots) { T.dist[v] = INF; T.par[v] = -1; }
    std::vector<int> F = roots, inval = roots;
    while (comm.sum((i64)F.size()) > 0) {
        comm.exchange(F, T.dist);
#pragma omp parallel for schedule(dynamic, 64) if ((int)F.size() > GRAIN)
        for (int j = 0; j < (int)F.size(); ++j) {
            auto& b = wk.buf[omp_get_thread_num()];
            g.forOut(F[j], [&](int v, int e) {   // a vertex has one parent edge, so one writer
                int p;
#pragma omp atomic read
                p = T.par[v];
                if (p != e) return;
#pragma omp atomic write
                T.par[v] = -1;
                store(T.dist[v], INF); b.push_back(v);
            });
        }
        F.clear(); wk.gather(F); inval.insert(inval.end(), F.begin(), F.end());
    }
    st.invalidated = (i64)inval.size();
    for (int v : inval) wk.mark[v] = 1;
    for (int v : cand) if (v != s && !wk.mark[v]) { wk.mark[v] = 1; inval.push_back(v); }
    st.touched += (i64)inval.size();
#pragma omp parallel for schedule(dynamic, 64) if ((int)inval.size() > GRAIN)
    for (int j = 0; j < (int)inval.size(); ++j) {
        int v = inval[j]; wk.mark[v] = 0;
        if (reselect(g, obj, T, v)) wk.buf[omp_get_thread_num()].push_back(v);
    }
    F.clear(); wk.gather(F);
    propagate(g, obj, T, s, F, comm, wk, st);
    return st;
}

// Step 0: changed edges grouped by destination, one entry per affected destination.
struct Groups { std::vector<int> v; std::vector<int> size; };
inline Groups groupChanges(const Graph& g, const std::vector<int>& delDst) {
    Groups G; std::vector<int> d = delDst; d.insert(d.end(), g.ddst.begin(), g.ddst.begin() + g.dm);
    std::sort(d.begin(), d.end());
    for (size_t i = 0; i < d.size();) { size_t j = i; while (j < d.size() && d[j] == d[i]) ++j; G.v.push_back(d[i]); G.size.push_back((int)(j - i)); i = j; }
    return G;
}
inline void sortBySize(Groups& G) {
    std::vector<int> p(G.v.size()); std::iota(p.begin(), p.end(), 0);
    std::sort(p.begin(), p.end(), [&](int a, int b) { return G.size[a] > G.size[b]; });
    Groups H; for (int i : p) { H.v.push_back(G.v[i]); H.size.push_back(G.size[i]); } G = std::move(H);
}
inline bool lostParent(const Graph& g, const Tree& T, int v) { int e = T.par[v]; return e >= 0 && e < g.m && !g.alive[e]; }

// Algorithm 1 as published. Step 1 uses schedule(runtime) for experiment E10.
template <class C>
Stats updateOriginal(const Graph& g, int obj, Tree& T, int s, const Groups& G, C& comm, Work& wk, double limit, double* step1 = nullptr) {
    wk.init(g.n); Stats st; std::vector<int> F; double t0 = wtime();
#pragma omp parallel for schedule(runtime)
    for (int j = 0; j < (int)G.v.size(); ++j) {
        int v = G.v[j]; bool ch = false;
        if (v == s) continue;
        if (lostParent(g, T, v)) ch = reselect(g, obj, T, v);
        else if (g.dm) g.forInserted(v, obj, [&](int e, int u, int w) {
            i64 d = load(T.dist[u]);
            if (d < INF && d + w < T.dist[v]) { store(T.dist[v], d + w); T.par[v] = e; ch = true; }
        });
        if (ch) wk.buf[omp_get_thread_num()].push_back(v);
    }
    wk.gather(F); st.touched = (i64)G.v.size();
    if (step1) *step1 = wtime() - t0;
    propagate(g, obj, T, s, F, comm, wk, st, limit);
    return st;
}

// Algorithm 1 with the two-phase deletion rule.
template <class C> Stats updateSafe(const Graph& g, int obj, Tree& T, int s, const Groups& G, C& comm, Work& wk) {
    wk.init(g.n); std::vector<int> roots, cand;
    for (int v : G.v) { if (v == s) continue; if (lostParent(g, T, v)) roots.push_back(v); else cand.push_back(v); }
    return safeUpdate(g, obj, T, s, roots, cand, comm, wk);
}

// ---------------------------------------------------------------- Algorithm 2
// Combined graph: the union of the k trees. W' = k + 1 - sum 1/Pref_i, scaled by 12 so
// that it is an exact integer for Pref in {1,2,3,4}.
struct Combined { Graph g; std::vector<int> orig; };
constexpr int SCALE = 12;

inline void combine(const Graph& g, const std::vector<Tree>& T, const std::vector<int>& pref, Combined& c) {
    const int k = (int)T.size(), n = g.n, own = g.nOwn;
    Graph& h = c.g; h.n = n; h.nOwn = own; h.k = 1; h.dm = 0; h.ioff.resize(n + 1); h.ioff[0] = 0;
    auto collect = [&](int v, int* id, int* wt) {
        int q = 0;
        for (int i = 0; i < k; ++i) {
            int e = T[i].par[v]; if (e < 0) continue;
            int j = 0; while (j < q && id[j] != e) ++j;
            if (j == q) { id[q] = e; wt[q++] = SCALE * (k + 1); }
            wt[j] -= SCALE / pref[i];
        }
        return q;
    };
#pragma omp parallel for schedule(static)
    for (int v = 0; v < own; ++v) { int id[8], wt[8]; h.ioff[v + 1] = collect(v, id, wt); }
    for (int v = 0; v < own; ++v) h.ioff[v + 1] += h.ioff[v];
    for (int v = own; v < n; ++v) h.ioff[v + 1] = h.ioff[v];
    h.m = h.ioff[n]; h.src.resize(h.m); h.w.resize(h.m); h.alive.assign(h.m, 1); c.orig.resize(h.m);
    std::vector<int> cnt(n + 1, 0);
#pragma omp parallel for schedule(static)
    for (int v = 0; v < own; ++v) {
        int id[8], wt[8], q = collect(v, id, wt), b = h.ioff[v];
        for (int j = 0; j < q; ++j) {
            c.orig[b + j] = id[j]; h.w[b + j] = wt[j]; int u = h.src[b + j] = g.source(id[j]);
#pragma omp atomic
            cnt[u + 1]++;
        }
    }
    for (int i = 0; i < n; ++i) cnt[i + 1] += cnt[i];
    h.ooff = cnt; h.oadj.resize(h.m); h.oeid.resize(h.m);
#pragma omp parallel for schedule(static)
    for (int v = 0; v < own; ++v)
        for (int e = h.ioff[v]; e < h.ioff[v + 1]; ++e) {
            int p, u = h.src[e];
#pragma omp atomic capture
            p = cnt[u]++;
            h.oadj[p] = v; h.oeid[p] = e;
        }
}

// Extension 3: carry the previous combined tree over and update only where the combined graph changed.
template <class C>
Stats solveIncremental(const Combined& a, const Tree& Ta, const Combined& b, Tree& Tb, int s, C& comm, Work& wk) {
    const int own = b.g.nOwn; wk.init(b.g.n);
    Tb.dist = Ta.dist; Tb.dist.resize(b.g.n, INF); Tb.par.assign(own, -1);
    std::vector<std::vector<int>> R(omp_get_max_threads()), N(omp_get_max_threads());
#pragma omp parallel for schedule(static)
    for (int v = 0; v < own; ++v) {
        if (v == s) continue;
        const int pe = Ta.par[v]; bool root = pe >= 0, better = false;
        for (int e = b.g.ioff[v]; e < b.g.ioff[v + 1]; ++e) {
            int old = -1;
            for (int f = a.g.ioff[v]; f < a.g.ioff[v + 1]; ++f) if (a.orig[f] == b.orig[e]) old = f;
            if (old < 0 || b.g.w[e] < a.g.w[old]) better = true;
            if (old >= 0 && old == pe && b.g.w[e] <= a.g.w[old]) { root = false; Tb.par[v] = e; }
        }
        if (root) R[omp_get_thread_num()].push_back(v);
        else if (better) N[omp_get_thread_num()].push_back(v);
    }
    std::vector<int> roots, cand;
    for (auto& x : R) roots.insert(roots.end(), x.begin(), x.end());
    for (auto& x : N) cand.insert(cand.end(), x.begin(), x.end());
    return safeUpdate(b.g, 0, Tb, s, roots, cand, comm, wk);
}

// Original weight vectors along the final tree (n x k, INF if unreachable). Shared memory only.
inline std::vector<i64> restoreCosts(const Graph& g, const Combined& c, const Tree& T, int s, Work& wk) {
    const int k = g.k; std::vector<i64> cost((size_t)g.n * k, INF); wk.init(g.n);
    for (int i = 0; i < k; ++i) cost[(size_t)s * k + i] = 0;
    std::vector<int> F{s};
    while (!F.empty()) {
#pragma omp parallel for schedule(dynamic, 64) if ((int)F.size() > GRAIN)
        for (int j = 0; j < (int)F.size(); ++j) {
            int u = F[j]; auto& b = wk.buf[omp_get_thread_num()];
            c.g.forOut(u, [&](int v, int e) {
                if (T.par[v] != e) return;
                for (int i = 0; i < k; ++i) cost[(size_t)v * k + i] = cost[(size_t)u * k + i] + g.weight(c.orig[e], i);
                b.push_back(v);
            });
        }
        F.clear(); wk.gather(F);
    }
    return cost;
}
