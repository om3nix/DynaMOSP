"""Presentation with speaker notes. Run from the project folder: python scripts/slides.py"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from numbers_ import *
from pptx import Presentation
from pptx.dml.color import RGBColor as C
from pptx.enum.text import MSO_ANCHOR
from pptx.util import Inches as I, Pt

R, S, N = "roadNet-CA", "rgg18", "rand19"; INK, BLUE, MUTE = C(0x1B, 0x24, 0x30), C(0x1F, 0x5A, 0x99), C(0x5D, 0x68, 0x75)
P = Presentation(); P.slide_width, P.slide_height = I(13.333), I(7.5)
LT, LC = P.slide_layouts[0], P.slide_layouts[5]
def style(tf, size, color=INK, bold=False):
    for a in tf.paragraphs:
        for r in a.runs: r.font.size = Pt(size); r.font.color.rgb = color; r.font.bold = bold; r.font.name = "Calibri"
def slide(title, notes):
    s = P.slides.add_slide(LC); h = s.shapes.title; h.left, h.top, h.width, h.height = I(.7), I(.45), I(11.9), I(1.05)
    h.text_frame.text = title; h.text_frame.word_wrap = True; h.text_frame.vertical_anchor = MSO_ANCHOR.TOP; style(h.text_frame, 30, INK, True); h.text_frame.paragraphs[0].alignment = 1
    s.notes_slide.notes_text_frame.text = notes
    b = s.shapes.add_textbox(I(12.1), I(6.95), I(.7), I(.35)); b.text_frame.text = str(len(P.slides)); style(b.text_frame, 11, MUTE); return s
def text(s, L, x, y, w, h, size=20, gap=12):
    tf = s.shapes.add_textbox(I(x), I(y), I(w), I(h)).text_frame; tf.word_wrap = True
    for i, l in enumerate(L):
        a = tf.paragraphs[0] if i == 0 else tf.add_paragraph(); a.space_after = Pt(gap)
        for j, part in enumerate(l.split("**")):
            r = a.add_run(); r.text = part; r.font.size = Pt(size); r.font.bold = j % 2 == 1; r.font.color.rgb = BLUE if j % 2 else INK; r.font.name = "Calibri"
def pic(s, n, x=6.6, y=1.75, w=6.2): s.shapes.add_picture(f"results/fig/{n}.png", I(x), I(y), I(w))
def table(s, rows, x, y, w, col, size=16, rowh=.46):
    T = s.shapes.add_table(len(rows), len(rows[0]), I(x), I(y), I(w), I(rowh * len(rows))).table
    for j, c in enumerate(col): T.columns[j].width = I(c)
    for i, r in enumerate(rows):
        for j, v in enumerate(r):
            c = T.cell(i, j); c.text = str(v); c.fill.solid(); c.fill.fore_color.rgb = BLUE if i == 0 else C(255, 255, 255) if i % 2 else C(0xF1, 0xF5, 0xF9)
            style(c.text_frame, size, C(255, 255, 255) if i == 0 else INK, i == 0); c.vertical_anchor = MSO_ANCHOR.MIDDLE

s = P.slides.add_slide(LT); h, u = s.shapes.title, s.placeholders[1]
h.left, h.top, h.width, h.height = I(.9), I(1.9), I(11.5), I(2); h.text_frame.text = "Updating multi-objective shortest paths in parallel"; h.text_frame.word_wrap = True; h.text_frame.vertical_anchor = MSO_ANCHOR.BOTTOM; style(h.text_frame, 46, INK, True); h.text_frame.paragraphs[0].alignment = 1
u.left, u.top, u.width, u.height = I(.9), I(4.15), I(11.5), I(1.8); u.text_frame.text = "DynaMOSP with OpenMP and MPI\nMohammad Mehran Chaudhary (232433), Muhammad Arham (231599), Ameer Abdullah (233087)\nParallel and Distributed Programming"; style(u.text_frame, 20, MUTE)
for a in u.text_frame.paragraphs: a.alignment = 1
s.notes_slide.notes_text_frame.text = "Introduce the team. One sentence: we rebuilt a 2025 IEEE TPDS algorithm in C++, removed two of its limits, and carried it over to MPI."

s = slide("Networks change faster than paths can be recomputed", "A route planner weighs distance, time and fuel. Roads open and close. DynaMOSP repairs the old answer. The three gaps are named by the authors themselves.")
text(s, ["A path often has to balance several objectives, such as distance, time and fuel.", "Finding all best trade-offs is NP-hard, so **DynaMOSP** (IEEE TPDS, 2025) keeps one good path and repairs it after each batch of changes.", "**Three gaps we worked on**", "1.  It runs on a single machine only.", "2.  It assumes the graph never becomes disconnected.", "3.  It recomputes its final step every time."], .7, 1.8, 11.6, 5, 22, 14)

s = slide("DynaMOSP repairs k trees, merges them and solves once", "Walk through the four rows. Stress that one thread owns each vertex, so there are no write conflicts.")
table(s, [["Step", "What happens", "Our change"], ["Group", "Changed edges are grouped by destination vertex", "MPI: sent to the process that owns the vertex"], ["Update k trees", "Affected vertices pick a new best parent until nothing changes", "Safe deletion; MPI: ghost distances exchanged every round"], ["Combine", "The k trees form one small graph, weighted by preference", "MPI: built without communication"], ["Solve", "A shortest path tree of that graph gives the answer", "Reuses the previous tree"]], .7, 1.85, 11.9, [2, 5.2, 4.7], 17, .8)

s = slide("Deleted edges can trap the original rule in an endless loop", "Vertex A loses its parent. Its child B still has an old finite distance, so A picks B. Then B sees A got longer and grows too. Nothing stops this if there is no route to the source. Our rule sets the whole subtree to infinity first.")
text(s, ["**Published rule**", "A vertex that lost its parent picks the best in-neighbour, which may be its own child.", "If that part is cut off from the source, parent and child keep raising each other\u2019s distance forever."], .7, 1.8, 5.6, 4.5)
text(s, ["**Our two-phase rule**", "Invalidate: set the vertex and its whole subtree to infinity.", "Reconnect: let these vertices choose only valid neighbours, then propagate.", "Distances can now only go down, so the loop always ends."], 6.9, 1.8, 5.7, 4.5)

s = slide("Every result was checked against an independent answer", "Gate 1 and Gate 2 come from our proposal. Pareto quality is lower than the paper's 94 percent; say so openly, the graphs and weights are different.")
table(s, [["Check", "Compared with", "Result"], ["780 random updates", "Sequential Dijkstra", "0 mismatches"], [f"{nchk} experiment configurations", "Dijkstra / OpenMP version", "0 mismatches"], ["Returned paths, k = 2 and 3", "Exact Pareto sets", f"{f(q.pareto_optimal_pct.min(), 0)}\u2013{f(q.pareto_optimal_pct.max(), 0)}% optimal"]], .7, 1.9, 11.9, [4.5, 4.2, 3.2], 20, .72)
text(s, ["Setup: one laptop, Intel i5-8365U, 4 cores and 8 threads, 16 GB memory.", "Graphs: roadNet-CA (2.0 M vertices, real), rgg-18 (random geometric) and rand-19 (uniform random)."], .7, 5.2, 11.9, 1.6, 18)

s = slide(f"Eight threads make the update {f(min(speedup(g, 8) for g in G), 1)} to {f(max(speedup(g, 8) for g in G), 1)} times faster", "Only four physical cores, so the ideal line stops being reachable after 4 threads.")
text(s, [f"With 4 threads, one per core, speedup is {f(min(speedup(g, 4) for g in G), 1)} to {f(max(speedup(g, 4) for g in G), 1)}.", "Hyper-threading adds a little more.", "Updating the k trees at the same time is slower, because only k threads have work."], .7, 1.9, 5.4, 4.5); pic(s, "threads")

s = slide("Updating wins on shallow graphs, recomputing wins on deep ones", "This is our most important finding. On a road network a tree is hundreds of levels deep, so one deleted edge detaches a huge subtree.")
text(s, [f"**rand-19:** recomputing takes {f(gain(N, 100), 0)}\u00d7 as long for 100 changes and {f(gain(N, 100000), 1)}\u00d7 for 100,000.", f"**roadNet-CA:** the update wins at 100 changes, but takes {f(1 / gain(R, 50000), 1)}\u00d7 as long as recomputing at 50,000.", "Road trees are hundreds of levels deep, so a large batch touches almost every vertex."], .7, 1.9, 5.5, 4.8); pic(s, "gain")

s = slide(f"The published rule never finished on {len(stuck)} of 9 disconnecting batches", "Time limit 20 seconds. On rand-19 it did finish because small detached clusters there rarely contain cycles.")
rows = [["Update time (s), 50K changes", "Published", "Two-phase"]]
for g in G:
    a = o("E8", g, "original_disconnecting"); rows += [[f"{G[g]}, connected", t(o("E8", g, "original_connected")["update"]), t(o("E8", g, "two_phase_connected")["update"])], [f"{G[g]}, disconnecting", t(a["update"]) if a.check == "match" else "no result after 20 s", t(o("E8", g, "two_phase_disconnecting")["update"])]]
table(s, rows, .7, 1.85, 7.6, [3.8, 2.2, 1.6], 17, .56)
text(s, [f"On small connected batches our rule costs up to {f(max(rule(g, b) for g in G for b in (1000, 10000, 50000)), 0)}% more.", f"On large ones it is {f(-max(rule(g, 50000) for g in G), 0)}\u2013{f(-min(rule(g, 50000) for g in G), 0)}% faster."], 8.8, 1.9, 3.9, 4)

s = slide("The incremental final step helps only when few tree edges change", "Negative values mean the incremental version is slower. Be honest about it.")
text(s, [f"**rand-19:** {f(saved(N, 100, 'random'), 0)}% of the solve time disappears for 100 changes, {f(saved(N, 10000, 'random'), 0)}% for 10,000.", f"**roadNet-CA:** it helps for 1,000 local changes ({f(saved(R, 1000, 'local'), 0)}%), and is slower otherwise.", "**rgg-18:** it never helps."], .7, 1.9, 5.5, 4.8); pic(s, "incremental")

b8 = p("road50k", 8)
s = slide(f"MPI gives {f(p('road50k', 1).total / b8.total, 1)}\u00d7 with 8 processes on the road network", "All processes run on one laptop, so there is no real network cost here. On rand-19 threads are better than processes.")
text(s, [f"On roadNet-CA, 8 processes ({t(b8.total)} s) beat 8 threads in one process ({t(p('road50k', 1, 8).total)} s).", f"On rand-19 threads win: {t(p('rand50k', 1, 8).total)} s against {t(p('rand50k', 8).total)} s, because {f(p('rand50k', 8).cut_pct, 0)}% of the edges cross processes.", "All processes ran on one laptop, so network cost is not measured."], .7, 1.9, 5.5, 4.8); pic(s, "mpi_strong")

h8 = p("road50k", 8, part="hash")
s = slide(f"A good partition makes MPI {f(h8.total / b8.total, 1)} times faster", "METIS was planned but had no ready package on Windows. BFS partition: number vertices in BFS order and cut into equal parts.")
text(s, [f"A random (hash) partition cuts {f(h8.cut_pct, 0)}% of the edges and sends {h8.bytes / 1e6:,.0f} MB.", f"Our BFS partition cuts {f(b8.cut_pct, 1)}% and sends {b8.bytes / 1e6:.0f} MB.", "The simple block partition does well too, because the file already numbers nearby places together."], .7, 1.9, 5.5, 4.8); pic(s, "partition")

s = slide("Update small batches, recompute large ones on deep graphs", "Close with the practical rule. Then offer the demo: bench test, and mpiexec with work/demo.")
text(s, ["**What we showed**", "DynaMOSP can be rebuilt from its pseudocode, and one code base serves both OpenMP and MPI.", "The two-phase rule removes the connectivity assumption.", "The best choice depends on tree depth and batch size."], .7, 1.8, 5.7, 5)
text(s, ["**Limits and next steps**", "One laptop with four cores; two of the three graphs are synthetic.", "Next: several machines, a METIS partition, and an automatic choice between updating and recomputing."], 6.9, 1.8, 5.7, 5)
P.save("DynaMOSP_Slides.pptx"); print("slides saved", len(P.slides))
