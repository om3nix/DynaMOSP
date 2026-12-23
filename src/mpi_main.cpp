// Extension 1: hybrid MPI + OpenMP DynaMOSP.
// Each rank stores the in-edges of the vertices it owns, plus ghost distances of remote
// in-neighbours. A superstep is one round of dynamosp.hpp with a ghost exchange.
// usage: mpiexec -n P mpi_dynamosp <prefix> <block|hash|part-file> <threads> <reps>
#include <mpi.h>
#include "dynamosp.hpp"
#include <cstring>
#include <unordered_map>

static int rk, np;
template <class T> std::vector<T> alltoallv(const std::vector<std::vector<T>>& out, std::vector<int>* cntOut = nullptr) {
    std::vector<int> sc(np), rc(np), sd(np), rd(np); int S = 0, R = 0;
    for (int r = 0; r < np; ++r) sc[r] = (int)(out[r].size() * sizeof(T));
    MPI_Alltoall(sc.data(), 1, MPI_INT, rc.data(), 1, MPI_INT, MPI_COMM_WORLD);
    for (int r = 0; r < np; ++r) { sd[r] = S; S += sc[r]; rd[r] = R; R += rc[r]; }
    std::vector<T> sb(S / sizeof(T)), rb(R / sizeof(T)); size_t p = 0;
    for (auto& o : out) { std::copy(o.begin(), o.end(), sb.begin() + p); p += o.size(); }
    MPI_Alltoallv(sb.data(), sc.data(), sd.data(), MPI_BYTE, rb.data(), rc.data(), rd.data(), MPI_BYTE, MPI_COMM_WORLD);
    if (cntOut) { cntOut->resize(np); for (int r = 0; r < np; ++r) (*cntOut)[r] = rc[r] / (int)sizeof(T); }
    return rb;
}

struct Msg { int id, pad; i64 d; };
struct MpiComm {
    std::vector<std::vector<std::pair<int, int>>> sub;   // own vertex -> (rank, id of its ghost there)
    std::vector<std::vector<Msg>> out; int nOwn = 0; double time = 0; i64 bytes = 0, steps = 0;
    void exchange(std::vector<int>& F, std::vector<i64>& dist) {
        double t = MPI_Wtime(); steps++;
        for (auto& o : out) o.clear();
        for (int v : F) if (v < nOwn) for (auto& p : sub[v]) out[p.first].push_back({p.second, 0, dist[v]});
        for (auto& o : out) bytes += (i64)(o.size() * sizeof(Msg));
        for (auto& m : alltoallv(out)) { dist[m.id] = m.d; F.push_back(m.id); }
        time += MPI_Wtime() - t;
    }
    i64 sum(i64 x) { double t = MPI_Wtime(); i64 y; MPI_Allreduce(&x, &y, 1, MPI_LONG_LONG, MPI_SUM, MPI_COMM_WORLD); time += MPI_Wtime() - t; return y; }
};

int main(int argc, char** argv) {
    int prov; MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &prov);
    MPI_Comm_rank(MPI_COMM_WORLD, &rk); MPI_Comm_size(MPI_COMM_WORLD, &np);
    std::string pre = argv[1], pm = argv[2]; int thr = std::atoi(argv[3]), reps = std::atoi(argv[4]); omp_set_num_threads(thr);

    // --- partition loader: keep only the in-edges of owned vertices
    std::ifstream f(pre + ".graph", std::ios::binary); int h[4]; f.read((char*)h, 16); const int n = h[0], m = h[1], k = h[2], src = h[3];
    std::vector<int> off(n + 1); f.read((char*)off.data(), 4LL * (n + 1));
    std::vector<int> part(n);
    if (pm == "block") for (int v = 0; v < n; ++v) part[v] = (int)((i64)v * np / n);
    else if (pm == "hash") for (int v = 0; v < n; ++v) part[v] = (int)(splitmix(v) % np);
    else { std::ifstream p(pm, std::ios::binary); p.read((char*)part.data(), 4LL * n); }
    std::vector<int> gid, lid(n, -1);   // lid is only an index; no edge or distance data is replicated
    for (int v = 0; v < n; ++v) if (part[v] == rk) { lid[v] = (int)gid.size(); gid.push_back(v); }
    Graph g; g.k = k; g.nOwn = (int)gid.size(); g.ioff.push_back(0);
    for (int v : gid) g.ioff.push_back(g.ioff.back() + off[v + 1] - off[v]);
    g.m = g.ioff.back(); g.src.resize(g.m); g.w.resize((size_t)g.m * k); g.alive.assign(g.m, 1);
    {
        std::vector<int> buf(m); f.read((char*)buf.data(), 4LL * m);
        for (int i = 0; i < g.nOwn; ++i) std::copy(buf.begin() + off[gid[i]], buf.begin() + off[gid[i] + 1], g.src.begin() + g.ioff[i]);
        buf.clear(); buf.shrink_to_fit(); std::vector<int> wb((size_t)m * k); f.read((char*)wb.data(), 4LL * m * k);
        for (int i = 0; i < g.nOwn; ++i) std::copy(wb.begin() + (size_t)off[gid[i]] * k, wb.begin() + (size_t)off[gid[i] + 1] * k, g.w.begin() + (size_t)g.ioff[i] * k);
    }
    MpiComm comm; comm.nOwn = g.nOwn; comm.sub.resize(g.nOwn); comm.out.resize(np);
    auto ghost = [&](int v) { if (lid[v] < 0) { lid[v] = (int)gid.size(); gid.push_back(v); } return lid[v]; };
    i64 cut = 0; for (int& u : g.src) { cut += part[u] != rk; u = ghost(u); }
    // tell the owner of every ghost from index `from` on that this rank needs its distance
    auto subscribe = [&](int from) {
        std::vector<std::vector<std::pair<int, int>>> q(np); for (int i = from; i < (int)gid.size(); ++i) q[part[gid[i]]].push_back({gid[i], i});
        std::vector<int> c; auto in = alltoallv(q, &c); size_t p = 0; std::vector<int> fresh;
        for (int r = 0; r < np; ++r) for (int j = 0; j < c[r]; ++j, ++p) { int v = lid[in[p].first]; comm.sub[v].push_back({r, in[p].second}); fresh.push_back(v); }
        std::sort(fresh.begin(), fresh.end()); fresh.erase(std::unique(fresh.begin(), fresh.end()), fresh.end()); return fresh;
    };
    subscribe(g.nOwn); g.n = (int)gid.size(); for (int v = g.nOwn; v < g.n; ++v) g.ioff.push_back(g.m); g.buildOut();
    const int s = part[src] == rk ? lid[src] : -1;
    std::vector<int> pref(k); std::iota(pref.begin(), pref.end(), 1);
    Work wk; std::vector<Tree> T0(k); for (int i = 0; i < k; ++i) solveScratch(g, i, T0[i], s, comm, wk);

    // --- route every changed edge from rank 0 to the owner of its destination
    std::vector<std::vector<int>> dq(np), iq(np); const int rec = 2 + k;
    if (rk == 0) {
        std::ifstream b(pre + ".batch", std::ios::binary); int q[2]; b.read((char*)q, 8); std::vector<int> e(q[0]), d(q[0]), x((size_t)q[1] * rec);
        b.read((char*)e.data(), 4LL * q[0]); b.read((char*)d.data(), 4LL * q[0]); b.read((char*)x.data(), 4LL * x.size());
        for (int j = 0; j < q[0]; ++j) { dq[part[d[j]]].push_back(e[j]); dq[part[d[j]]].push_back(d[j]); }
        for (int j = 0; j < q[1]; ++j) { auto& o = iq[part[x[(size_t)j * rec + 1]]]; o.insert(o.end(), x.begin() + (size_t)j * rec, x.begin() + (size_t)(j + 1) * rec); }
    }
    MPI_Barrier(MPI_COMM_WORLD); double tr = MPI_Wtime();
    auto de = alltoallv(dq), in = alltoallv(iq); Batch b; std::vector<int> dd;
    for (size_t j = 0; j < de.size(); j += 2) { int v = lid[de[j + 1]]; b.del.push_back(g.ioff[v] + de[j] - off[de[j + 1]]); dd.push_back(v); }
    int before = (int)gid.size();
    for (size_t j = 0; j < in.size(); j += rec) b.ins.push_back({ghost(in[j]), lid[in[j + 1]], std::vector<int>(in.begin() + j + 2, in.begin() + j + rec)});
    auto fresh = subscribe(before);   // insertions can create new ghosts
    g.n = (int)gid.size(); g.ioff.resize(g.n + 1, g.m); g.ooff.resize(g.n + 1, g.m); g.apply(b);
    for (auto& t : T0) { t.dist.resize(g.n, INF); auto F = fresh; comm.exchange(F, t.dist); }
    auto G = groupChanges(g, dd); tr = MPI_Wtime() - tr;

    // --- timed update
    std::vector<double> tot, com, upd, sol; std::vector<Tree> T; Combined C; Tree M; i64 bytes = 0, steps = 0;
    for (int q = 0; q < reps; ++q) {
        T = T0; wk = Work(); wk.init(g.n); comm.time = 0; comm.bytes = 0; comm.steps = 0; MPI_Barrier(MPI_COMM_WORLD); double t0 = MPI_Wtime();
        for (int i = 0; i < k; ++i) updateSafe(g, i, T[i], s, G, comm, wk);
        double t1 = MPI_Wtime(); combine(g, T, pref, C); double t2 = MPI_Wtime(); solveScratch(C.g, 0, M, s, comm, wk); double t3 = MPI_Wtime();
        double x[4] = {t3 - t0, comm.time, t1 - t0, t3 - t2}, y[4]; MPI_Allreduce(x, y, 4, MPI_DOUBLE, MPI_MAX, MPI_COMM_WORLD);
        double cs; MPI_Allreduce(&comm.time, &cs, 1, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
        tot.push_back(y[0]); com.push_back(cs / np); upd.push_back(y[2]); sol.push_back(y[3]); bytes = comm.sum(comm.bytes); steps = comm.steps;
    }

    // --- Gate 2: distances equal those of the OpenMP version; the final tree is a shortest path fixed point
    std::ifstream e(pre + ".expect", std::ios::binary); std::vector<i64> ref(n); i64 bad = 0;
    for (int i = 0; i < k; ++i) { e.read((char*)ref.data(), 8LL * n); for (int v = 0; v < g.nOwn; ++v) bad += ref[gid[v]] != T[i].dist[v]; }
    for (int v = 0; v < g.nOwn; ++v) if (v != s) { i64 x = INF; C.g.forIn(v, 0, [&](int, int u, int w) { if (M.dist[u] < INF) x = std::min(x, M.dist[u] + w); }); bad += x != M.dist[v]; }
    bad = comm.sum(bad); cut = comm.sum(cut); i64 own = g.m, mx; MPI_Allreduce(&own, &mx, 1, MPI_LONG_LONG, MPI_MAX, MPI_COMM_WORLD);
    i64 gh = comm.sum(g.n - g.nOwn);
    if (rk == 0) {
        auto med = [](std::vector<double> x) { std::sort(x.begin(), x.end()); return x[x.size() / 2]; };
        std::string base = pre.substr(pre.find_last_of("/\\") + 1), p = pm == "block" || pm == "hash" ? pm : "bfs";
        printf("MPI,%s,%d,%d,%d,%s,%.6f,%.6f,%.6f,%.6f,%.6f,%lld,%lld,%.3f,%lld,%.3f,%s\n", base.c_str(), k, np, thr, p.c_str(), med(tot), med(upd), med(sol), med(com), tr,
               steps, bytes, 100.0 * cut / m, gh, (double)mx * np / m, bad ? "MISMATCH" : "match");
    }
    MPI_Finalize(); return 0;
}
