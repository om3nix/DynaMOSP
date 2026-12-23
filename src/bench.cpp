// OpenMP driver: correctness tests (Gate 1), Pareto quality, experiments E1-E4 and E8-E10,
// and "prep", which writes the inputs of the MPI program.
#include "dynamosp.hpp"
#include <cstring>
#include <map>

static NoComm nc;
static double now() { return wtime(); }
static double med(std::vector<double> x) { std::sort(x.begin(), x.end()); return x[x.size() / 2]; }
static std::vector<int> prefs(int k) { std::vector<int> p(k); for (int i = 0; i < k; ++i) p[i] = i + 1; return p; }

struct Ctx { std::string name; Graph g; int s = 0; std::vector<Tree> T; Combined C; Tree M; Work wk; };

static void initTrees(Ctx& c) {
    c.T.assign(c.g.k, Tree());
    for (int i = 0; i < c.g.k; ++i) solveScratch(c.g, i, c.T[i], c.s, nc, c.wk);
    combine(c.g, c.T, prefs(c.g.k), c.C);
    solveScratch(c.C.g, 0, c.M, c.s, nc, c.wk);
}
static Ctx makeCtx(const std::string& spec, int k) {
    Ctx c; c.name = spec; int n;
    std::vector<std::pair<int, int>> E;
    if (spec.rfind("rgg", 0) == 0) { n = 1 << std::stoi(spec.substr(3)); E = rggEdges(n, 1); }
    else if (spec.rfind("rand", 0) == 0) { n = 1 << std::stoi(spec.substr(4)); E = randomEdges(n, 8 * n, 1); }
    else E = readEdges("data/" + spec + ".bin", n);
    c.g = fromEdges(n, k, E, 5); c.s = pickSource(c.g); initTrees(c);
    return c;
}

// Insertions join random vertices with below-average weights. Deletions are edges of the current trees.
// connected: a deletion is taken back if a vertex would become unreachable.
// local: an insertion joins two vertices three hops apart instead of two random ones.
static Batch makeBatch(Ctx& c, int changes, int delPct, bool connected, uint64_t seed, bool local = false) {
    std::mt19937_64 rng(seed); Batch b; Graph& g = c.g;
    int nd = (int)((i64)changes * delPct / 100), ni = changes - nd;
    auto reach = reachable(g, c.s); std::vector<int> R;
    for (int v = 0; v < g.n; ++v) if (reach[v] && v != c.s) R.push_back(v);
    for (int j = 0; j < ni; ++j) {
        Insertion x; x.u = R[rng() % R.size()]; x.v = R[rng() % R.size()];
        if (local) { x.v = x.u; for (int h = 0; h < 3; ++h) { int a = g.ooff[x.v], d = g.ooff[x.v + 1] - a; if (d) x.v = g.oadj[a + rng() % d]; } }
        if (x.u == x.v || x.v == c.s) { --j; continue; }
        for (int i = 0; i < g.k; ++i) x.w.push_back(1 + (int)(rng() % (WMAX / 2)));
        b.ins.push_back(x);
    }
    std::vector<uint8_t> taken(g.m, 0), banned(g.m, 0);
    for (int round = 0; round < 8 && (int)b.del.size() < nd; ++round) {
        for (i64 tries = 0; (int)b.del.size() < nd && tries < 20LL * nd + 1000; ++tries) {
            int e = c.T[rng() % g.k].par[R[rng() % R.size()]];
            if (e >= 0 && !taken[e] && !banned[e]) { taken[e] = 1; b.del.push_back(e); }
        }
        if (!connected) break;
        for (int e : b.del) g.alive[e] = 0;
        auto r = reachable(g, c.s); std::vector<int> bad;
        for (int v : R) if (!r[v]) for (int i = 0; i < g.k; ++i) { int e = c.T[i].par[v]; if (e >= 0 && taken[e]) bad.push_back(e); }
        for (int e : b.del) g.alive[e] = 1;
        for (int e : bad) { taken[e] = 0; banned[e] = 1; }
        b.del.erase(std::remove_if(b.del.begin(), b.del.end(), [&](int e) { return !taken[e]; }), b.del.end());
    }
    return b;
}
// Cut clusters of about 8 vertices off from the rest of the graph.
static int addCuts(Ctx& c, Batch& b, int clusters, uint64_t seed) {
    std::mt19937_64 rng(seed); Graph& g = c.g; std::vector<uint8_t> del(g.m, 0), in(g.n, 0);
    for (int e : b.del) del[e] = 1;
    int total = 0;
    for (int q = 0; q < clusters; ++q) {
        int v = rng() % g.n; if (c.T[0].dist[v] >= INF || in[v]) continue;
        std::vector<int> B{v}; in[v] = 1;
        for (size_t h = 0; h < B.size() && B.size() < 8; ++h)
            g.forOut(B[h], [&](int u, int) { if (!in[u] && u != c.s && B.size() < 8) { in[u] = 1; B.push_back(u); } });
        for (int x : B) for (int e = g.ioff[x]; e < g.ioff[x + 1]; ++e)
            if (std::find(B.begin(), B.end(), g.src[e]) == B.end() && !del[e]) { del[e] = 1; b.del.push_back(e); }
        total += (int)B.size();
    }
    b.ins.erase(std::remove_if(b.ins.begin(), b.ins.end(), [&](const Insertion& x) { return in[x.v]; }), b.ins.end());
    return total;
}
static std::vector<int> delDst(const Graph& g, const Batch& b) {
    std::vector<int> d; for (int e : b.del) d.push_back(int(std::upper_bound(g.ioff.begin(), g.ioff.end(), e) - g.ioff.begin()) - 1); return d;
}

struct Opt { bool safe = true, incr = false, conc = false; double limit = 60; };
struct Res { double upd = 0, comb = 0, solve = 0, restore = 0; Stats st; std::vector<Tree> T; Combined C; Tree M; std::vector<i64> cost;
    double total() const { return upd + comb + solve + restore; } };

static Res runOnce(Ctx& c, const Groups& G, const Opt& o) {   // the batch must already be applied to c.g
    Res r; r.T = c.T; int k = c.g.k; double t = now();
    std::vector<Stats> st(k);
    if (o.conc) {
        static std::vector<Work> W; if ((int)W.size() < k) W.resize(k);
        for (auto& w : W) w.init(c.g.n);
        t = now(); omp_set_max_active_levels(1);
#pragma omp parallel for schedule(dynamic, 1)
        for (int i = 0; i < k; ++i) st[i] = updateSafe(c.g, i, r.T[i], c.s, G, nc, W[i]);
    } else for (int i = 0; i < k; ++i)
        st[i] = o.safe ? updateSafe(c.g, i, r.T[i], c.s, G, nc, c.wk) : updateOriginal(c.g, i, r.T[i], c.s, G, nc, c.wk, o.limit / k);
    r.upd = now() - t;
    for (auto& x : st) { r.st.rounds += x.rounds; r.st.touched += x.touched; r.st.invalidated += x.invalidated; r.st.converged &= x.converged; }
    if (!r.st.converged) return r;
    t = now(); combine(c.g, r.T, prefs(k), r.C); r.comb = now() - t;
    t = now();
    if (o.incr) solveIncremental(c.C, c.M, r.C, r.M, c.s, nc, c.wk); else solveScratch(r.C.g, 0, r.M, c.s, nc, c.wk);
    r.solve = now() - t;
    t = now(); r.cost = restoreCosts(c.g, r.C, r.M, c.s, c.wk); r.restore = now() - t;
    return r;
}
static bool check(Ctx& c, const Res& r) {   // Gate 1
    for (int i = 0; i < c.g.k; ++i) if (dijkstra(c.g, i, c.s) != r.T[i].dist) return false;
    return dijkstra(r.C.g, 0, c.s) == r.M.dist;
}
static void row(const std::string& ex, Ctx& c, int thr, int batch, int dp, const std::string& var, const std::vector<Res>& R, const std::string& ok) {
    std::vector<double> a, b, d, e, t; for (auto& r : R) { a.push_back(r.upd); b.push_back(r.comb); d.push_back(r.solve); e.push_back(r.restore); t.push_back(r.total()); }
    auto& s = R[0].st;
    printf("%s,%s,%d,%d,%d,%d,%s,%.6f,%.6f,%.6f,%.6f,%.6f,%lld,%lld,%lld,%s\n", ex.c_str(), c.name.c_str(), c.g.k, thr, batch, dp, var.c_str(),
           med(a), med(b), med(d), med(e), med(t), s.rounds, s.touched, s.invalidated, ok.c_str());
    fflush(stdout);
}
static void measure(const std::string& ex, Ctx& c, Batch& b, int thr, int batch, int dp, const std::string& var, const Opt& o, int reps, bool verify = true) {
    omp_set_num_threads(thr); c.wk = Work(); auto G = groupChanges(c.g, delDst(c.g, b));
    std::vector<Res> R;
    for (int i = 0; i < reps; ++i) { R.push_back(runOnce(c, G, o)); if (i) { R[i].T.clear(); R[i].C = Combined(); R[i].cost.clear(); } if (!R[0].st.converged) break; }
    std::string ok = !R[0].st.converged ? "did_not_terminate" : !verify ? "-" : check(c, R[0]) ? "match" : "MISMATCH";
    row(ex, c, thr, batch, dp, var, R, ok);
}
// Baselines on the updated graph: frontier Bellman-Ford per objective, and k sequential Dijkstras side by side.
static void scratch(const std::string& ex, Ctx& c, int thr, int batch, int dp, int reps) {
    omp_set_num_threads(thr); c.wk = Work();
    for (int kind = 0; kind < 2; ++kind) {
        std::vector<Res> R;
        for (int q = 0; q < reps; ++q) {
            Res r; r.T.assign(c.g.k, Tree()); double t = now();
            if (kind == 0) for (int i = 0; i < c.g.k; ++i) solveScratch(c.g, i, r.T[i], c.s, nc, c.wk);
            else {
#pragma omp parallel for schedule(dynamic, 1)
                for (int i = 0; i < c.g.k; ++i) r.T[i].dist = dijkstra(c.g, i, c.s);
            }
            r.upd = now() - t;
            if (kind == 0) {
                t = now(); combine(c.g, r.T, prefs(c.g.k), r.C); r.comb = now() - t;
                t = now(); solveScratch(r.C.g, 0, r.M, c.s, nc, c.wk); r.solve = now() - t;
                t = now(); restoreCosts(c.g, r.C, r.M, c.s, c.wk); r.restore = now() - t;
            }
            r.T.clear(); r.C = Combined(); R.push_back(std::move(r));
        }
        row(ex, c, thr, batch, dp, kind ? "dijkstra_trees_only" : "scratch_bf", R, "-");
    }
}

static int tests() {   // many small graphs, successive batches, connected and disconnecting
    int runs = 0, bad = 0, cut = 0, incBad = 0;
    for (int seed = 1; seed <= 60; ++seed) {
        int n = 200 + 37 * seed, k = 2 + seed % 3; Ctx c; c.name = "random";
        c.g = fromEdges(n, k, seed % 2 ? randomEdges(n, n * (2 + seed % 5), seed) : rggEdges(n, seed), seed);
        c.s = pickSource(c.g); omp_set_num_threads(1 + seed % 8); initTrees(c);
        for (int step = 0; step < 5; ++step) {
            bool conn = step % 2 == 0; Batch b = makeBatch(c, 20 + n / 10, 25 * (1 + step % 3), conn, seed * 100 + step);
            if (!conn) addCuts(c, b, 3, seed);
            auto dst = delDst(c.g, b); c.g.apply(b); auto G = groupChanges(c.g, dst); c.wk = Work();
            Opt o; o.incr = true; Res r = runOnce(c, G, o); bool ok = check(c, r); ++runs; bad += !ok;
            Tree M; solveScratch(r.C.g, 0, M, c.s, nc, c.wk); incBad += M.dist != r.M.dist;
            Opt cc; cc.conc = true; ++runs; bad += !check(c, runOnce(c, G, cc));
            if (conn) { Opt p; p.safe = false; Res q = runOnce(c, G, p); ++runs; bad += !(q.st.converged && check(c, q)); }
            for (i64 d : r.T[0].dist) if (d >= INF) { ++cut; break; }
            auto map = c.g.consolidate();               // next time step
            for (auto& t : r.T) for (int& e : t.par) if (e >= 0) e = map[e];
            for (int& e : r.C.orig) e = map[e];
            c.T = std::move(r.T); c.C = std::move(r.C); c.M = std::move(r.M);
        }
    }
    printf("Gate 1: %d updates checked against Dijkstra, %d mismatches; %d batches left unreachable vertices; incremental solve mismatches %d\n", runs, bad, cut, incBad);
    return bad + incBad;
}

static void quality() {
    puts("n,m,k,pref,reachable,pareto_optimal_pct,labels");
    for (int k = 2; k <= 3; ++k) for (int n : {500, 1000, 2000}) {
        i64 opt = 0, tot = 0, lab = 0; int m = 0;
        for (int seed = 1; seed <= 5; ++seed) {
            Ctx c; c.name = "random"; c.g = fromEdges(n, k, randomEdges(n, 5 * n, seed), seed); m = c.g.m; c.s = pickSource(c.g); initTrees(c);
            Batch b = makeBatch(c, n / 10, 50, false, seed); auto dst = delDst(c.g, b); c.g.apply(b);
            Res r = runOnce(c, groupChanges(c.g, dst), Opt()); auto P = paretoSets(c.g, c.s);
            for (int v = 0; v < n; ++v) if (!P[v].empty() && v != c.s) {
                ++tot; lab += (i64)P[v].size(); std::vector<i64> x(r.cost.begin() + (size_t)v * k, r.cost.begin() + (size_t)(v + 1) * k);
                opt += std::find(P[v].begin(), P[v].end(), x) != P[v].end();
            }
        }
        printf("%d,%d,%d,1..k,%lld,%.2f,%.1f\n", n, m, k, tot / 5, 100.0 * opt / tot, (double)lab / tot); fflush(stdout);
    }
}

template <class T> static void put(std::ofstream& f, const std::vector<T>& v) { f.write((const char*)v.data(), (std::streamsize)(v.size() * sizeof(T))); }
static void prep(const std::string& spec, int k, int changes, int dp, bool cuts, const std::string& out) {
    Ctx c = makeCtx(spec, k); Batch b = makeBatch(c, changes, dp, false, 11); if (cuts) addCuts(c, b, 50, 3);
    std::ofstream g(out + ".graph", std::ios::binary); std::vector<int> h{c.g.n, c.g.m, k, c.s}; put(g, h); put(g, c.g.ioff); put(g, c.g.src); put(g, c.g.w);
    // Locality partition: number vertices in BFS order (undirected view), then cut the order into equal parts.
    std::vector<int> ord; std::vector<uint8_t> seen(c.g.n, 0);
    auto bfs = [&](int r, std::vector<int>& q) { size_t h0 = q.size(); q.push_back(r); seen[r] = 1;
        for (size_t h = h0; h < q.size(); ++h) { int v = q[h]; auto go = [&](int u) { if (!seen[u]) { seen[u] = 1; q.push_back(u); } };
            c.g.forOut(v, [&](int u, int) { go(u); }); c.g.forIn(v, 0, [&](int, int u, int) { go(u); }); } };
    std::vector<int> probe; bfs(c.s, probe); std::fill(seen.begin(), seen.end(), 0); bfs(probe.back(), ord);
    for (int v = 0; v < c.g.n; ++v) if (!seen[v]) bfs(v, ord);
    for (int p : {2, 4, 8}) { std::vector<int> part(c.g.n); for (int j = 0; j < c.g.n; ++j) part[ord[j]] = (int)((i64)j * p / c.g.n); std::ofstream o(out + ".bfs" + std::to_string(p), std::ios::binary); put(o, part); }
    auto dst = delDst(c.g, b); c.g.apply(b);
    std::ofstream f(out + ".batch", std::ios::binary); std::vector<int> q{(int)b.del.size(), (int)b.ins.size()}; put(f, q); put(f, b.del); put(f, dst);
    for (auto& x : b.ins) { std::vector<int> y{x.u, x.v}; y.insert(y.end(), x.w.begin(), x.w.end()); put(f, y); }
    Res r = runOnce(c, groupChanges(c.g, dst), Opt());
    std::ofstream e(out + ".expect", std::ios::binary); for (auto& t : r.T) put(e, t.dist);
    printf("prep %s n=%d m=%d s=%d gate1=%s\n", out.c_str(), c.g.n, c.g.m, c.s, check(c, r) ? "match" : "MISMATCH");
}

int main(int argc, char** argv) {
    std::string ex = argc > 1 ? argv[1] : "test", gname = argc > 2 ? argv[2] : "rgg16";
    const int P = argc > 3 && ex != "prep" ? std::atoi(argv[3]) : 8, reps = gname == "roadNet-CA" ? 3 : 5;
    omp_set_schedule(omp_sched_dynamic, 64);
    if (ex == "test") return tests();
    if (ex == "quality") { quality(); return 0; }
    if (ex == "prep") { prep(gname, std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5]), std::atoi(argv[6]), argv[7]); return 0; }
    auto with = [&](Ctx& c, Batch b, auto f) { c.g.apply(b); f(b); c.g.revert(b); };
    std::vector<int> thr; for (int t = 1; t <= P; t *= 2) thr.push_back(t);
    if (ex == "E1") {
        Ctx c = makeCtx(gname, 3);
        for (int dp : {25, 50, 75}) with(c, makeBatch(c, 50000, dp, true, 1), [&](Batch& b) {
            for (int t : thr) { Opt o; measure("E1", c, b, t, 50000, dp, "two_phase", o, reps, t == P); }
            if (dp == 50) for (int t : thr) scratch("E1", c, t, 50000, dp, 3);
            if (dp == 50) { Opt o; o.conc = true; measure("E1", c, b, P, 50000, dp, "concurrent_trees", o, reps); }
        });
    } else if (ex == "E2") {
        Ctx c = makeCtx(gname, 3);
        for (int B : {100, 1000, 10000, 25000, 50000, 100000}) with(c, makeBatch(c, B, 50, true, 2), [&](Batch& b) {
            Opt o; measure("E2", c, b, P, B, 50, "two_phase", o, reps); o.incr = true; measure("E2", c, b, P, B, 50, "two_phase_incremental", o, reps); scratch("E2", c, P, B, 50, 3); });
    } else if (ex == "E3") {
        for (int k : {2, 3, 4}) { Ctx c = makeCtx(gname, k); with(c, makeBatch(c, 50000, 50, true, 3), [&](Batch& b) { measure("E3", c, b, P, 50000, 50, "two_phase", Opt(), reps); }); }
    } else if (ex == "E4") {   // E4 and E9
        Ctx c = makeCtx(gname, 2);
        for (bool local : {false, true}) for (int B : {100, 1000, 10000, 50000}) with(c, makeBatch(c, B, 50, true, 4, local), [&](Batch& b) {
            std::string q = local ? "_local" : "_random"; Opt o; measure("E4", c, b, P, B, 50, "recomputed_solve" + q, o, reps); o.incr = true; measure("E4", c, b, P, B, 50, "incremental_solve" + q, o, reps);
            scratch(local ? "E4_local" : "E4_random", c, P, B, 50, 3); });
    } else if (ex == "E8") {
        Ctx c = makeCtx(gname, 2);
        for (int B : {1000, 10000, 50000}) {
            Batch b0 = makeBatch(c, B, 50, true, 8), b1 = b0; addCuts(c, b1, 20, 9);
            for (int cut = 0; cut < 2; ++cut) with(c, cut ? b1 : b0, [&](Batch& b) {
                std::string q = cut ? "_disconnecting" : "_connected"; Opt o; o.limit = 20; measure("E8", c, b, P, B, 50, "two_phase" + q, o, 3);
                o.safe = false; measure("E8", c, b, P, B, 50, "original" + q, o, 3); });
        }
    } else if (ex == "E10") {   // Step 1 only, skewed batch: 90% of 400K insertions go to 1% of the destinations, neighbours in id order
        Ctx c = makeCtx(gname, 2); std::mt19937_64 rng(10); Batch b; int hot = 100;
        for (int j = 0; j < 400000; ++j) { Insertion x; x.u = rng() % c.g.n; x.v = j % 10 ? 1 + (int)(rng() % hot) : (int)(rng() % c.g.n); if (x.v == c.s) continue; x.w = {1 + (int)(rng() % 500), 1 + (int)(rng() % 500)}; b.ins.push_back(x); }
        c.g.apply(b); auto G = groupChanges(c.g, {}); auto H = G; sortBySize(H); omp_set_num_threads(P); c.wk = Work(); c.wk.init(c.g.n);
        struct S { const char* n; omp_sched_t s; int ch; bool sorted; };
        for (auto z : {S{"static", omp_sched_static, 0, false}, S{"dynamic_64", omp_sched_dynamic, 64, false}, S{"dynamic_1", omp_sched_dynamic, 1, false}, S{"guided", omp_sched_guided, 1, false}, S{"dynamic_1_size_sorted", omp_sched_dynamic, 1, true}}) {
            omp_set_schedule(z.s, z.ch); std::vector<double> t;
            for (int q = 0; q < 31; ++q) { Tree T = c.T[0]; double s1; updateOriginal(c.g, 0, T, c.s, z.sorted ? H : G, nc, c.wk, -1.0, &s1); t.push_back(s1); }
            printf("E10,%s,2,%d,400000,0,%s,%.6f,0,0,0,%.6f,0,%d,0,-\n", c.name.c_str(), P, z.n, med(t), med(t), (int)G.v.size()); fflush(stdout);
        }
    }
    return 0;
}
