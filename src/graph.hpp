// Graph storage, loaders, generators, batches and the sequential references.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <numeric>
#include <queue>
#include <random>
#include <string>
#include <vector>
#include <omp.h>

using i64 = long long;
constexpr i64 INF = (i64)4e18;
constexpr int WMAX = 1000;  // edge weights are uniform integers in [1, WMAX]

// omp_get_wtime has a 1 ms resolution with MinGW, so a steady clock is used instead.
inline double wtime() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

inline uint64_t splitmix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

struct Insertion { int u, v; std::vector<int> w; };
struct Batch {
    std::vector<int> del;         // ids of deleted base edges
    std::vector<Insertion> ins;   // sorted by destination once applied
};

// Two CSR structures. The id of an edge is its position in the in-CSR, so parent
// selection scans memory sequentially. Deleted edges are flagged in place; inserted
// edges live in a small CSR of their own and have ids m, m+1, ...
// Vertices [0,nOwn) are owned. In the MPI version [nOwn,n) are ghost copies.
struct Graph {
    int n = 0, nOwn = 0, k = 0, m = 0, dm = 0;
    std::vector<int> ioff, src, w;        // in-edges (w has k entries per edge)
    std::vector<int> ooff, oadj, oeid;    // out-edges
    std::vector<uint8_t> alive;
    std::vector<int> dioff, dsrc, ddst, dw, dooff, doadj, doeid;

    int source(int e) const { return e < m ? src[e] : dsrc[e - m]; }
    int weight(int e, int i) const { return e < m ? w[(size_t)e * k + i] : dw[(size_t)(e - m) * k + i]; }

    template <class F> void forIn(int v, int i, F f) const {
        for (int e = ioff[v]; e < ioff[v + 1]; ++e)
            if (alive[e]) f(e, src[e], w[(size_t)e * k + i]);
        if (dm) forInserted(v, i, f);
    }
    template <class F> void forInserted(int v, int i, F f) const {
        for (int j = dioff[v]; j < dioff[v + 1]; ++j) f(m + j, dsrc[j], dw[(size_t)j * k + i]);
    }
    template <class F> void forOut(int u, F f) const {
        for (int p = ooff[u]; p < ooff[u + 1]; ++p)
            if (alive[oeid[p]]) f(oadj[p], oeid[p]);
        if (dm) for (int p = dooff[u]; p < dooff[u + 1]; ++p) f(doadj[p], doeid[p]);
    }

    void buildOut() {
        ooff.assign(n + 1, 0); oadj.resize(m); oeid.resize(m);
        for (int e = 0; e < m; ++e) ooff[src[e] + 1]++;
        for (int i = 0; i < n; ++i) ooff[i + 1] += ooff[i];
        std::vector<int> pos(ooff.begin(), ooff.end() - 1);
        for (int v = 0; v < nOwn; ++v)
            for (int e = ioff[v]; e < ioff[v + 1]; ++e) { int p = pos[src[e]]++; oadj[p] = v; oeid[p] = e; }
    }

    void apply(Batch& b) {
        for (int e : b.del) alive[e] = 0;
        std::stable_sort(b.ins.begin(), b.ins.end(), [](const Insertion& a, const Insertion& c) { return a.v < c.v; });
        dm = (int)b.ins.size();
        dioff.assign(n + 1, 0); dooff.assign(n + 1, 0);
        dsrc.resize(dm); ddst.resize(dm); dw.resize((size_t)dm * k); doadj.resize(dm); doeid.resize(dm);
        for (int j = 0; j < dm; ++j) {
            dsrc[j] = b.ins[j].u; ddst[j] = b.ins[j].v;
            for (int i = 0; i < k; ++i) dw[(size_t)j * k + i] = b.ins[j].w[i];
            dioff[ddst[j] + 1]++; dooff[dsrc[j] + 1]++;
        }
        for (int i = 0; i < n; ++i) { dioff[i + 1] += dioff[i]; dooff[i + 1] += dooff[i]; }
        std::vector<int> pos(dooff.begin(), dooff.end() - 1);
        for (int j = 0; j < dm; ++j) { int p = pos[dsrc[j]]++; doadj[p] = ddst[j]; doeid[p] = m + j; }
    }
    void revert(const Batch& b) { for (int e : b.del) alive[e] = 1; dm = 0; }

    // Merge a batch into the base CSR. Returns old id -> new id (-1 if deleted).
    std::vector<int> consolidate() {
        std::vector<int> remap(m + dm, -1), noff(n + 1, 0), ns, nw;
        for (int v = 0; v < nOwn; ++v) {
            forIn(v, 0, [&](int e, int u, int) {
                remap[e] = (int)ns.size(); ns.push_back(u);
                for (int i = 0; i < k; ++i) nw.push_back(weight(e, i));
            });
            noff[v + 1] = (int)ns.size();
        }
        for (int v = nOwn; v < n; ++v) noff[v + 1] = noff[v];
        ioff.swap(noff); src.swap(ns); w.swap(nw);
        m = (int)src.size(); dm = 0; alive.assign(m, 1);
        buildOut();
        return remap;
    }
};

inline Graph fromEdges(int n, int k, const std::vector<std::pair<int, int>>& E, uint64_t seed) {
    Graph g; g.n = g.nOwn = n; g.k = k; g.m = (int)E.size();
    g.ioff.assign(n + 1, 0); g.src.resize(g.m); g.w.resize((size_t)g.m * k); g.alive.assign(g.m, 1);
    for (auto& e : E) g.ioff[e.second + 1]++;
    for (int i = 0; i < n; ++i) g.ioff[i + 1] += g.ioff[i];
    std::vector<int> pos(g.ioff.begin(), g.ioff.end() - 1);
    for (auto& e : E) g.src[pos[e.second]++] = e.first;
    for (size_t j = 0; j < g.w.size(); ++j) g.w[j] = 1 + (int)(splitmix(seed * 1000003ULL + j) % WMAX);
    g.buildOut();
    return g;
}

// Random geometric graph, r = 0.55 sqrt(ln n / n): the recipe of rgg_n_2_20_s0.
// Vertices are numbered cell by cell, so neighbouring ids are close in space.
inline std::vector<std::pair<int, int>> rggEdges(int n, uint64_t seed) {
    double r = 0.55 * std::sqrt(std::log((double)n) / n);
    int c = std::max(1, (int)(1.0 / r));
    std::vector<std::pair<double, double>> p(n);
    for (int i = 0; i < n; ++i)
        p[i] = {(splitmix(seed + 2ULL * i) >> 11) * 0x1.0p-53, (splitmix(seed + 2ULL * i + 1) >> 11) * 0x1.0p-53};
    auto cell = [&](const std::pair<double, double>& q) { return (i64)std::min(c - 1, (int)(q.second * c)) * c + std::min(c - 1, (int)(q.first * c)); };
    std::sort(p.begin(), p.end(), [&](auto& a, auto& b) { return cell(a) < cell(b); });
    std::vector<int> start((size_t)c * c + 1, 0);
    for (auto& q : p) start[cell(q) + 1]++;
    for (size_t i = 0; i + 1 < start.size(); ++i) start[i + 1] += start[i];
    std::vector<std::pair<int, int>> E;
    for (int i = 0; i < n; ++i) {
        int cx = std::min(c - 1, (int)(p[i].first * c)), cy = std::min(c - 1, (int)(p[i].second * c));
        for (int y = std::max(0, cy - 1); y <= std::min(c - 1, cy + 1); ++y)
            for (int x = std::max(0, cx - 1); x <= std::min(c - 1, cx + 1); ++x)
                for (int j = start[(size_t)y * c + x]; j < start[(size_t)y * c + x + 1]; ++j) {
                    double dx = p[i].first - p[j].first, dy = p[i].second - p[j].second;
                    if (i != j && dx * dx + dy * dy <= r * r) E.push_back({i, j});
                }
    }
    return E;
}

inline std::vector<std::pair<int, int>> randomEdges(int n, int m, uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::vector<std::pair<int, int>> E;
    while ((int)E.size() < m) { int u = rng() % n, v = rng() % n; if (u != v) E.push_back({u, v}); }
    std::sort(E.begin(), E.end()); E.erase(std::unique(E.begin(), E.end()), E.end());
    return E;
}

// Binary edge list written by scripts/prepare.py: int32 n, int32 m, then m pairs.
inline std::vector<std::pair<int, int>> readEdges(const std::string& f, int& n) {
    std::ifstream in(f, std::ios::binary);
    if (!in) { std::cerr << "cannot open " << f << "\n"; std::exit(1); }
    int m; in.read((char*)&n, 4); in.read((char*)&m, 4);
    std::vector<std::pair<int, int>> E(m); in.read((char*)E.data(), (std::streamsize)m * 8);
    return E;
}

// ---------------------------------------------------------------- references
inline std::vector<uint8_t> reachable(const Graph& g, int s) {
    std::vector<uint8_t> r(g.n, 0); std::vector<int> q{s}; r[s] = 1;
    for (size_t h = 0; h < q.size(); ++h) g.forOut(q[h], [&](int v, int) { if (!r[v]) { r[v] = 1; q.push_back(v); } });
    return r;
}
inline int pickSource(const Graph& g) {
    for (uint64_t t = 0;; ++t) {
        int s = (int)(splitmix(77 + t) % g.n); auto r = reachable(g, s);
        if (std::accumulate(r.begin(), r.end(), (i64)0) > g.n / 2 || t > 200) return s;
    }
}
inline std::vector<i64> dijkstra(const Graph& g, int obj, int s) {
    std::vector<i64> d(g.n, INF); d[s] = 0;
    using P = std::pair<i64, int>;
    std::priority_queue<P, std::vector<P>, std::greater<P>> q; q.push({0, s});
    while (!q.empty()) {
        auto [x, u] = q.top(); q.pop();
        if (x > d[u]) continue;
        g.forOut(u, [&](int v, int e) { i64 y = x + g.weight(e, obj); if (y < d[v]) { d[v] = y; q.push({y, v}); } });
    }
    return d;
}

// Exact Pareto sets from s to every vertex (label setting in lexicographic order).
inline std::vector<std::vector<std::vector<i64>>> paretoSets(const Graph& g, int s) {
    std::vector<std::vector<std::vector<i64>>> L(g.n);
    using Lab = std::pair<std::vector<i64>, int>;
    std::priority_queue<Lab, std::vector<Lab>, std::greater<Lab>> q;
    q.push({std::vector<i64>(g.k, 0), s});
    auto dom = [&](const std::vector<std::vector<i64>>& S, const std::vector<i64>& c) {
        for (auto& a : S) { bool le = true; for (int i = 0; i < g.k && le; ++i) le = a[i] <= c[i]; if (le) return true; }
        return false;
    };
    while (!q.empty()) {
        auto [c, u] = q.top(); q.pop();
        if (dom(L[u], c)) continue;
        L[u].push_back(c);
        g.forOut(u, [&](int v, int e) {
            auto x = c; for (int i = 0; i < g.k; ++i) x[i] += g.weight(e, i);
            if (!dom(L[v], x)) q.push({x, v});
        });
    }
    return L;
}
