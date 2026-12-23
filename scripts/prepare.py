"""SNAP .txt.gz -> binary edge list (int32 n, m, then pairs). cit-Patents is symmetrised."""
import gzip, sys
import numpy as np, pandas as pd
src, dst, sym = sys.argv[1], sys.argv[2], len(sys.argv) > 3
a = pd.read_csv(gzip.open(src, "rt"), sep="\t", comment="#", header=None, dtype=np.int64).values
if sym: a = np.vstack([a, a[:, ::-1]])
a = a[a[:, 0] != a[:, 1]]
ids, inv = np.unique(a.ravel(), return_inverse=True)
a = inv.reshape(-1, 2)
n = len(ids)
key = np.unique(a[:, 0].astype(np.int64) * n + a[:, 1])
e = np.stack([key // n, key % n], 1).astype(np.int32)
with open(dst, "wb") as f:
    np.array([n, len(e)], np.int32).tofile(f); e.tofile(f)
print(dst, "n", n, "directed edges", len(e))
