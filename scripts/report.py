"""IEEE-style two-column report. Run from the project folder: python scripts/report.py"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from numbers_ import *
from docx import Document
from docx.enum.section import WD_SECTION
from docx.enum.text import WD_ALIGN_PARAGRAPH as AL
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Inches, Pt

D = Document(); st = D.styles["Normal"]; st.font.name = "Times New Roman"; st.font.size = Pt(10)
st.element.rPr.rFonts.set(qn("w:eastAsia"), "Times New Roman"); st.paragraph_format.space_after = Pt(0); st.paragraph_format.space_before = Pt(0)
for n, sz in (("Heading 1", 10), ("Heading 2", 10)):
    h = D.styles[n]; h.font.name = "Times New Roman"; h.font.size = Pt(sz); h.font.bold = False; h.font.color.rgb = None
    rf = h.element.rPr.rFonts
    for a in list(rf.attrib): del rf.attrib[a]
    rf.set(qn("w:ascii"), "Times New Roman"); rf.set(qn("w:hAnsi"), "Times New Roman")
    c = h.element.rPr.find(qn("w:color"))
    if c is not None: h.element.rPr.remove(c)
D.styles["Heading 1"].font.small_caps = True; D.styles["Heading 1"].paragraph_format.alignment = AL.CENTER; D.styles["Heading 2"].font.italic = True
for n, a, b in (("Heading 1", 8, 4), ("Heading 2", 6, 2)): D.styles[n].paragraph_format.space_before = Pt(a); D.styles[n].paragraph_format.space_after = Pt(b)
s = D.sections[0]; s.page_width, s.page_height = Inches(8.5), Inches(11)
s.left_margin = s.right_margin = Inches(.65); s.top_margin = Inches(.75); s.bottom_margin = Inches(.9)

def para(txt, indent=True, align=AL.JUSTIFY, size=None, after=0):
    x = D.add_paragraph(); x.alignment = align; x.paragraph_format.space_after = Pt(after)
    if indent: x.paragraph_format.first_line_indent = Inches(.14)
    for i, part in enumerate(txt.split("**")):
        r = x.add_run(part); r.bold = i % 2 == 1
        if size: r.font.size = Pt(size)
    return x
def H1(x): D.add_heading(x, 1)
def H2(x): D.add_heading(x, 2)
def items(L, num=False):
    for i, x in enumerate(L, 1):
        q_ = para((f"{i}) " if num else "\u2022 ") + x, False); q_.paragraph_format.left_indent = Inches(.2); q_.paragraph_format.first_line_indent = Inches(-.14)
ROM = ["I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"]; nt = [0]; nf = [0]
def table(title, head, rows, widths):
    x = para(f"TABLE {ROM[nt[0]]}", False, AL.CENTER, 8); x.paragraph_format.space_before = Pt(8); x.paragraph_format.keep_with_next = True; nt[0] += 1
    y = para(title, False, AL.CENTER, 8, 3); y.runs[0].font.small_caps = True; y.paragraph_format.keep_with_next = True
    T = D.add_table(rows=0, cols=len(head)); T.alignment = 1; T.autofit = False
    for i, r in enumerate([head] + rows):
        cs = T.add_row().cells
        for j, v in enumerate(r):
            cs[j].width = Inches(widths[j]); g = cs[j].paragraphs[0]; g.alignment = AL.LEFT if j == 0 else AL.CENTER; g.paragraph_format.keep_with_next = i < len(rows)
            u = g.add_run(str(v)); u.font.size = Pt(8); u.bold = i == 0
            b = OxmlElement("w:tcBorders")
            for e in (["top", "bottom"] if i == 0 else ["bottom"] if i == len(rows) else []):
                z = OxmlElement(f"w:{e}"); z.set(qn("w:val"), "single"); z.set(qn("w:sz"), "6"); b.append(z)
            cs[j]._tc.get_or_add_tcPr().append(b)
    D.add_paragraph().paragraph_format.space_after = Pt(2)
def figure(n, cap):
    nf[0] += 1; x = D.add_paragraph(); x.alignment = AL.CENTER; x.paragraph_format.space_before = Pt(6); x.paragraph_format.keep_with_next = True
    x.add_run().add_picture(f"results/fig/{n}.png", width=Inches(3.35)); para(f"Fig. {nf[0]}. {cap}", False, AL.JUSTIFY, 8, 6)

para("A Distributed-Memory Extension of DynaMOSP: Parallel Multi-Objective Shortest Path Updates in Large Dynamic Networks", False, AL.CENTER, 22, 8)
para("Mohammad Mehran Chaudhary (232433), Muhammad Arham (231599) and Ameer Abdullah (233087)", False, AL.CENTER, 11)
para("Course: Parallel and Distributed Programming", False, AL.CENTER, 10, 10)
sec = D.add_section(WD_SECTION.CONTINUOUS); co = sec._sectPr.find(qn("w:cols"))
if co is None: co = OxmlElement("w:cols"); sec._sectPr.append(co)
co.set(qn("w:num"), "2"); co.set(qn("w:space"), "290")

R, S, N = "roadNet-CA", "rgg18", "rand19"
hash8, bfs8 = p("road50k", 8, part="hash"), p("road50k", 8)
para(f"**Abstract\u2014DynaMOSP updates a multi-objective shortest path after a batch of edge insertions and deletions instead of recomputing it. We implement its OpenMP version in C++ from the published pseudocode and add three extensions: a hybrid MPI + OpenMP version, a deletion rule that stays correct when the graph becomes disconnected, and an incremental final step. All 780 updates of a randomised test suite match sequential Dijkstra, and every MPI run matches the OpenMP result. On a 4-core laptop the update reaches a speedup of {f(min(speedup(g, 8) for g in G), 1)} to {f(max(speedup(g, 8) for g in G), 1)} on 8 threads. The published deletion rule failed to terminate on {len(stuck)} of 9 disconnecting batches, while the new rule finished all of them. Updating beats recomputation by up to {f(gain(N, 100), 0)}\u00d7 on a low-diameter graph, but on a road network a batch of 1,000 random changes or more is updated more slowly than it is recomputed.**", False, size=9, after=4)
para("**Index Terms\u2014dynamic graphs, multi-objective shortest path, OpenMP, MPI, distributed memory.**", False, size=9)

H1("I. Introduction")
para("Finding one good path under several objectives is NP-hard, and real networks change while they are being queried. DynaMOSP [1] keeps one single-objective shortest path (SOSP) tree per objective, repairs the trees after a batch of changes, merges them into a small combined graph and extracts one multi-objective shortest path (MOSP) from it. The published work covers shared-memory CPUs and GPUs, assumes that deletions never disconnect the graph, and recomputes its last step on every update.")
para("This report makes four contributions:")
items(["a C++17 and OpenMP implementation of Algorithms 1 and 2 of [1], checked against sequential Dijkstra;", "a hybrid MPI + OpenMP version in which each process stores only the edges of its own vertices;", "a two-phase deletion rule for disconnected graphs, and an incremental final step;", "measurements on one laptop that show where each idea pays off and where it does not."], True)

H1("II. Background and Related Work")
para("Parallel single-source algorithms such as \u0394-stepping [5] recompute from scratch when the graph changes. Khanda et al. [3] gave a parallel template that recomputes only the affected vertices of one tree. paPaSearch [2] finds all Pareto-optimal paths on a static graph. DynaMOSP builds on an insert-only predecessor [4] and handles insertions and deletions together [1].")
H2("A. Algorithm 1: updating one tree")
items(["**Step 0** groups the changed edges by destination, so that one thread writes each vertex.", "**Step 1** relaxes inserted edges. A vertex whose tree edge was deleted picks its best parent among its in-neighbours.", "**Step 2** lets the out-neighbours of affected vertices re-select their parents, and repeats until no distance changes."])
H2("B. Algorithm 2: the multi-objective path")
para("The k updated trees are merged. An edge e of the combined graph has weight W\u2032(e) = k + 1 \u2212 \u03a3 1/Pref(i), summed over the trees i that contain e. A shortest path tree of this graph gives one path per vertex, and the original weight vectors are then restored along it.")

H1("III. Design and Implementation")
H2("A. Shared-memory baseline")
para("Two CSR structures hold in-edges and out-edges. The id of an edge is its position in the in-CSR, so parent selection reads memory sequentially. Deleted edges are flagged in place, and inserted edges live in a small CSR of their own. Affected vertices and candidates are kept in per-thread buffers. A mark array, set with an atomic capture, removes duplicates. This avoids scanning a |V|-sized bit array in every round, which matters on road networks where one update needs hundreds of rounds. Combined weights are multiplied by 12 and stored as integers, so distances can be compared exactly.")
H2("B. Extension 1: MPI + OpenMP")
para("Vertices are divided among the processes. A process stores the in-edges of its own vertices and ghost copies of the distances of remote in-neighbours. Rank 0 sends each changed edge to the owner of its destination; an insertion may create new ghosts, which are registered with their owners. One round of Step 2 becomes one superstep: the changed distances of boundary vertices are sent with MPI_Alltoallv, the receivers mark new candidates, and MPI_Allreduce on the number of changed vertices detects termination. A tree gives each vertex one parent edge, so the combined graph is built without communication. Both versions share one source file; only the communication object differs.")
para("Each process also keeps two integer arrays of length |V|, for ownership and for index translation, and the loader reads the input file through a temporary buffer. Edge and distance data are not replicated.")
H2("C. Extension 2: disconnection-safe deletion")
para("Under the published rule, a vertex that loses its tree edge may adopt its own descendant as parent. If the detached part contains a cycle and has no other route to the source, its distances grow forever. We use two phases. **Invalidate** sets the vertex and all its tree descendants to infinity, level by level. **Reconnect** lets every invalidated vertex choose among valid in-neighbours and then runs Step 2. After phase one every finite distance belongs to a path that still exists. Distances can therefore only decrease, and the loop must end. Vertices left at infinity are reported as unreachable.")
H2("D. Extension 3: incremental final step")
para("The previous combined graph and its tree are kept. Every vertex compares its few combined in-edges with the previous ones. A vertex whose tree edge disappeared or became heavier is invalidated, one that gained a new or cheaper edge becomes a candidate, and the two-phase update repairs the tree.")

H1("IV. Experimental Setup")
para("All runs use one laptop: an Intel Core i5-8365U with 4 cores and 8 hardware threads, 16 GB of DDR4-2667 memory and Windows 11, on mains power. The code is compiled with GCC 16.2 (-O3 -march=native) and uses MS-MPI. Times are medians of 5 runs (3 on roadNet-CA). MPI times are medians of 9 runs, or 3 for roadNet-CA and for weak scaling.")
table("Graphs", ["Graph", "Kind", "Vertices", "Directed edges"], [["roadNet-CA [7]", "road network", "1,965,206", "5,533,214"], ["rgg-18", "random geometric", "262,144", "3,099,346"], ["rand-19", "uniform random", "524,288", "4,194,269"]], [1, 1.05, .7, .7])
para("Each edge gets k random integer weights from 1 to 1000. Half of the changes are deletions of current tree edges unless stated otherwise. Insertions join two random vertices with below-average weights; **local** batches join vertices three hops apart instead. Unless a batch is called disconnecting, deletions that would cut a vertex off are replaced. Preferences are 1, 2, \u2026, k.")
H2("Changes from the proposal")
items(["cit-Patents was replaced by rand-19, because the download did not complete on our connection. The rgg graph is generated with the recipe of rgg_n_2_20_s0 at a smaller size.", "METIS [6] has no ready package for our Windows setup. We use a **BFS partition** instead: vertices are numbered in breadth-first order and cut into equal parts.", "No lab PCs were used. All MPI processes share one machine, so messages travel through memory and network cost is not measured.", "No paPaSearch implementation was used. The baseline is recomputation with the same code."])

H1("V. Correctness")
para(f"**Gate 1.** The test suite applies 300 successive batches to 60 random graphs with k = 2 to 4 and 1 to 8 threads. It runs sequential, concurrent and, on connected batches, the published variant: 780 updates in total. Every distance array equals that of sequential Dijkstra, and the incremental solve always equals a full solve. **Gate 2.** Every MPI run returns the distances of the OpenMP version. In the experiments below all {nchk} verified configurations match.")
table("Paths that are Pareto-optimal (random graphs, 5 seeds)", ["Vertices", "k = 2", "k = 3"], [[f"{n:,}"] + [f(q[(q.n == n) & (q.k == k)].pareto_optimal_pct.iloc[0], 1) + "%" for k in (2, 3)] for n in (500, 1000, 2000)], [1, .9, .9])
para(f"Table II compares the returned paths with the exact Pareto sets. Between {f(q.pareto_optimal_pct.min(), 0)}% and {f(q.pareto_optimal_pct.max(), 0)}% are optimal. The base paper reports over 94% on its own random graphs. Our share is lower, mostly for k = 2; the graphs and weights differ, so the two figures are not directly comparable.")

H1("VI. Results")
H2("A. Thread scaling (E1)")
figure("threads", "Speedup over one thread; 50,000 changes, 50% deletions, k = 3.")
para(f"Speedup on 4 threads is {f(speedup(R, 4), 1)} on roadNet-CA, {f(speedup(S, 4), 1)} on rgg-18 and {f(speedup(N, 4), 1)} on rand-19. Eight threads on the same four cores raise it to {f(speedup(R, 8), 1)}, {f(speedup(S, 8), 1)} and {f(speedup(N, 8), 1)}. The deletion share changes the time but not the trend. Running the k trees at the same time is slower than running them one after another (rand-19: {t(o('E1', N, 'concurrent_trees')['update'])} s against {t(o('E1', N, 'two_phase')['update'])} s), because only k = 3 threads then have work.")
H2("B. Update against recomputation (E2)")
figure("gain", "Recomputation time divided by update time, k = 3, 8 threads, full final solve. Below 1, recomputing is faster.")
table("Update against recomputation, k = 3, 8 threads (seconds)", ["Changes", "road upd.", "road rec.", "rand upd.", "rand rec."], [[f"{b:,}"] + [t(o("E2", g, v, b).total) for g in (R, N) for v in ("two_phase", "scratch_bf")] for b in (100, 1000, 10000, 25000, 50000, 100000)], [.7, .7, .7, .7, .7])
para(f"On rand-19 the full recomputation takes {f(gain(N, 100), 0)} times as long as the update for 100 changes and still {f(gain(N, 100000), 1)} times as long for 100,000. The incremental solve raises the first figure to {f(o('E2', N, 'scratch_bf', 100).total / o('E2', N, 'two_phase_incremental', 100).total, 0)}. On roadNet-CA the update wins only at 100 changes, and at 50,000 it takes {f(1 / gain(R, 50000), 1)} times as long as recomputing.")
para(f"The reason is the shape of the trees. A road tree is hundreds of levels deep, so one deletion detaches a large subtree: 50,000 changes invalidated {o('E2', R, 'two_phase').invalidated / 1e6:.1f} million tree entries out of 5.9 million. Many wavefronts then correct the same vertices repeatedly. Random insertions are also unrealistic long-range shortcuts on a road map. With 1,000 local changes and k = 2 the update is {f(o('E4_local', R, 'scratch_bf', 1000).total / o('E4', R, 'recomputed_solve_local', 1000).total, 1)}\u00d7 faster than recomputation.")
para(f"Sequential Dijkstra is a strong reference on this machine. With one Dijkstra per objective running side by side, the three trees of rand-19 take {t(o('E2', N, 'dijkstra_trees_only')['update'])} s, against {t(o('E2', N, 'two_phase')['update'])} s for updating them after 50,000 changes and {t(o('E2', N, 'two_phase', 100000)['update'])} s after 100,000.")
H2("C. Objectives and time per step (E3, E4)")
figure("steps", "Share of each step; 50,000 random changes, k = 2, 8 threads.")
para(f"From k = 2 to k = 4 the total grows from {t(o('E3', R, 'two_phase', k=2).total)} to {t(o('E3', R, 'two_phase', k=4).total)} s on roadNet-CA and from {t(o('E3', S, 'two_phase', k=2).total)} to {t(o('E3', S, 'two_phase', k=4).total)} s on rgg-18, close to linear. Tree updates take {f(share(R, 'update'), 0)}% of the time on roadNet-CA and {f(share(N, 'update'), 0)}% on rand-19. The final solve takes {f(share(R, 'solve'), 0)}% to {f(share(N, 'solve'), 0)}%, less than the roughly 20% in [1].")
H2("D. MPI strong scaling (E5)")
figure("mpi_strong", "Speedup over one MPI process; BFS partition, one thread per process, 50,000 changes, k = 2.")
inp = [("roadNet-CA, 50K", "road50k"), ("roadNet-CA, 1K", "road1k"), ("rgg-18, 50K", "rgg50k"), ("rand-19, 50K", "rand50k"), ("rand-19, 1K", "rand1k")]
table("Processes \u00d7 threads (seconds)", ["Graph, changes", "1\u00d71", "4\u00d71", "8\u00d71", "2\u00d74", "1\u00d78"], [[l] + [t(p(i, a, b).total) for a, b in ((1, 1), (4, 1), (8, 1), (2, 4), (1, 8))] for l, i in inp], [1.1, .47, .47, .47, .47, .47])
para(f"With 50,000 changes, eight processes are {f(p('road50k', 1).total / bfs8.total, 1)} times as fast as one on roadNet-CA. They also beat one process with eight threads ({t(bfs8.total)} s against {t(p('road50k', 1, 8).total)} s), which we attribute to better data locality; we did not measure cache misses. The average time in MPI calls, including waiting, is {f(100 * bfs8.comm / bfs8.total, 0)}% there. With 1,000 changes the best MPI configuration (4\u00d71) is only slightly faster than eight threads, and 8\u00d71 is slower.")
para(f"rand-19 behaves the opposite way. Its best partition still cuts {f(p('rand50k', 8).cut_pct, 0)}% of the edges into eight parts, and one process with eight threads is {f(p('rand50k', 8).total / p('rand50k', 1, 8).total, 1)} times as fast as eight processes.")
H2("E. MPI weak scaling (E6)")
W = [p(f"weak{16 + j}", a, part="block") for j, a in enumerate((1, 2, 4, 8))]
table("Weak scaling, 65,536 vertices and 8,000 changes per process", ["Processes", "Time (s)", "Supersteps", "Efficiency"], [[a, t(w.total), w.supersteps, f"{100 * W[0].total / w.total:.0f}%"] for a, w in zip((1, 2, 4, 8), W)], [.8, .8, .8, .8])
para("Efficiency falls for two reasons. The number of supersteps grows with the diameter of the larger graph, and the processes share four cores and one memory bus. Separate machines would remove the second cause and add network latency.")
H2("F. Partition quality (E7)")
figure("partition", "roadNet-CA with 50,000 changes under three partitions. Labels show the share of cut edges.")
para(f"With eight processes a random (hash) partition cuts {f(hash8.cut_pct, 0)}% of the edges and sends {hash8.bytes / 1e6:,.0f} MB. The BFS partition cuts {f(bfs8.cut_pct, 1)}% and sends {bfs8.bytes / 1e6:.0f} MB, and is {f(hash8.total / bfs8.total, 1)} times as fast. The plain block partition cuts even fewer edges ({f(p('road50k', 8, part='block').cut_pct, 1)}%), because the file already numbers nearby vertices together.")
H2("G. Disconnection-safe deletion (E8)")
def orig(g, b): r = o("E8", g, "original_disconnecting", b); return t(r["update"]) if r.check == "match" else "> 20 *"
table("Tree update time under both rules, k = 2 (seconds)", ["Graph, changes", "publ. conn.", "2-ph. conn.", "publ. disc.", "2-ph. disc."], [[f"{G[g]}, {b // 1000}K", t(o("E8", g, "original_connected", b)["update"]), t(o("E8", g, "two_phase_connected", b)["update"]), orig(g, b), t(o("E8", g, "two_phase_disconnecting", b)["update"])] for g in G for b in (1000, 10000, 50000)], [1.1, .6, .6, .6, .6])
para("* stopped by the time limit with distances still growing. \u201cpubl.\u201d is the published rule, \u201c2-ph.\u201d the two-phase rule.", False, size=8, after=3)
para(f"The published rule did not terminate on any disconnecting batch of roadNet-CA or rgg-18. It did terminate on rand-19, probably because a small detached cluster there rarely contains a cycle. On connected batches the two-phase rule costs up to {f(max(rule(g, b) for g in G for b in (1000, 10000, 50000)), 0)}% more ({G[S]}, 1,000 changes). For 50,000 changes it is faster on all three graphs, by {f(-max(rule(g, 50000) for g in G), 0)}% to {f(-min(rule(g, 50000) for g in G), 0)}%, because it avoids the slow growth of stale distances.")
H2("H. Incremental final step (E9)")
figure("incremental", "Solve time removed by the incremental step, k = 2, 8 threads. Negative values mean that it is slower.")
para(f"On rand-19 the incremental step removes {f(saved(N, 100, 'random'), 0)}% of the solve time for 100 random changes and {f(saved(N, 10000, 'random'), 0)}% for 10,000, but loses {f(-saved(N, 50000, 'random'), 0)}% at 50,000. On roadNet-CA it helps only for 1,000 local changes ({f(saved(R, 1000, 'local'), 0)}%), and it never helps on rgg-18. It pays off when few tree edges change. Otherwise the comparison and the invalidation cost more than a fresh solve.")
H2("I. Loop scheduling (E10)")
E = d[d.exp == "E10"].set_index("variant")["update"] * 1000
para(f"Step 1 was run on rgg-18 with 400,000 insertions, 90% of them aimed at 100 vertices. A static schedule takes {f(E['static'])} ms. Dynamic scheduling with chunks of 64 takes {f(E['dynamic_64'])} ms, chunks of one {f(E['dynamic_1'])} ms, size-sorted groups {f(E['dynamic_1_size_sorted'])} ms and guided {f(E['guided'])} ms. Dynamic scheduling fixes the imbalance and sorting adds nothing here. Step 1 lasts only milliseconds, so the total barely changes.")

H1("VII. Answers to the Research Questions")
items([f"**RQ1, scaling on commodity hardware.** Threads scale up to the four physical cores and gain a little from hyper-threading. The advantage over recomputation holds on a low-diameter graph but not for large random batches on high-diameter graphs.",
       f"**RQ2, when MPI pays off.** On one machine it wins for graphs that partition well and for large batches. It loses on random graphs. Communication and waiting take {f(100 * bfs8.comm / bfs8.total, 0)}% of the time on roadNet-CA with eight processes.",
       f"**RQ3, cost of safe deletion.** At most {f(max(rule(g, b) for g in G for b in (1000, 10000, 50000)), 0)}% on connected batches, and a gain for large ones. In return, termination is guaranteed.",
       f"**RQ4, incremental solve.** It removes up to {f(max(saved(g, b, l) for g in G for b in (100, 1000, 10000, 50000) for l in ('random', 'local')), 0)}% of the solve time for small batches on rand-19, and little or nothing on the high-diameter graphs."], True)

H1("VIII. Limitations")
items(["One laptop was used. Eight threads or processes share four cores, and no network was involved.", "Two of the three graphs are synthetic, and all weights are random.", "The BFS partition is simpler than METIS and may cut more edges.", "Each configuration uses one random batch; repeated runs measure timing noise, not variation between batches.", "Applying a batch to the CSR arrays is not included in the update time."])
H1("IX. Conclusion")
para("DynaMOSP can be reproduced from its pseudocode and carried over to MPI with the same core code. The two-phase deletion rule removes the connectivity assumption at a small cost. Updating is not always the right choice: on deep trees a large batch touches almost every vertex, and recomputation is then faster. A practical system should estimate the affected region first and choose between the two. Next steps are runs on several machines, a METIS partition and a cheaper repair of deep subtrees.")
H1("References")
for i, r in enumerate(['S. M. Shovan, A. Khanda, and S. K. Das, "Parallel multi objective shortest path update algorithm in large dynamic networks," IEEE Trans. Parallel Distrib. Syst., vol. 36, no. 5, pp. 932\u2013944, May 2025, doi: 10.1109/TPDS.2025.3536357.',
    'P. Sanders and L. Mandow, "Parallel label-setting multi-objective shortest path search," in Proc. IEEE 27th Int. Symp. Parallel Distrib. Process., 2013, pp. 215\u2013224.',
    'A. Khanda, S. Srinivasan, S. Bhowmick, B. Norris, and S. K. Das, "A parallel algorithm template for updating single-source shortest paths in large-scale dynamic networks," IEEE Trans. Parallel Distrib. Syst., vol. 33, no. 4, pp. 929\u2013940, Apr. 2022.',
    'A. Khanda, S. Shovan, and S. K. Das, "A parallel algorithm for updating a multi-objective shortest path in large dynamic networks," in Proc. Workshops Int. Conf. High Perform. Comput., Netw., Storage Anal., 2023, pp. 739\u2013746.',
    'U. Meyer and P. Sanders, "\u0394-stepping: A parallelizable shortest path algorithm," J. Algorithms, vol. 49, no. 1, pp. 114\u2013152, 2003.',
    'G. Karypis and V. Kumar, "A fast and high quality multilevel scheme for partitioning irregular graphs," SIAM J. Sci. Comput., vol. 20, no. 1, pp. 359\u2013392, 1998.',
    'J. Leskovec and A. Krevl, "SNAP datasets: Stanford large network dataset collection," Jun. 2014. [Online]. Available: http://snap.stanford.edu/data'], 1):
    x = para(f"[{i}] {r}", False, size=8); x.paragraph_format.left_indent = Inches(.22); x.paragraph_format.first_line_indent = Inches(-.22)
D.save("DynaMOSP_Report.docx"); print("report saved")
