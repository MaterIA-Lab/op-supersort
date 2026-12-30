"""Extract scheduled-departure keys from nycflights13 (tidyverse/nycflights13, data/flights.rda,
commit df98ef2) in the table's real within-day order (actual departure). Day blocks are put in
calendar order because the file stores months as 1, 10, 11, 12, 2, ..., 9. Needs pyreadr."""
import sys, datetime as dt
import numpy as np, pyreadr
df = pyreadr.read_r(sys.argv[1])["flights"]
base = dt.date(2013, 1, 1)
days = np.array([(dt.date(int(y), int(m), int(d)) - base).days for y, m, d in zip(df.year, df.month, df.day)], dtype=np.int64)
s = df.sched_dep_time.astype("int64").values
key = days * 1440 + (s // 100) * 60 + (s % 100)
if len(sys.argv) > 3 and sys.argv[3] == "calendar":
    key = key[np.argsort(days, kind="stable")]
key.astype(np.uint64).tofile(sys.argv[2])
