| file | log2 n | threads | seed | best prior reference | msd_tag64 | msd_narrow | ref/tag64 | ref/narrow | tag64/narrow |
|---|---|---|---|---|---|---|---|---|---|
| kv_holdout.csv | 19 | 1 | 271828 | tag_gather 6.70 ms | 5.94 ms | 5.34 ms | 1.13× | 1.25× | 1.11× |
| kv_holdout.csv | 19 | 1 | 31337 | tag_gather 8.06 ms | 7.26 ms | 6.56 ms | 1.11× | 1.23× | 1.11× |
| kv_holdout.csv | 19 | 4 | 271828 | tag_gather 2.64 ms | 2.20 ms | 2.02 ms | 1.20× | 1.30× | 1.09× |
| kv_holdout.csv | 19 | 4 | 31337 | ips2ra_par 3.40 ms | 2.56 ms | 2.29 ms | 1.33× | 1.49× | 1.12× |
| kv_holdout.csv | 25 | 1 | 271828 | tag_gather 907.41 ms | 611.66 ms | 558.53 ms | 1.48× | 1.62× | 1.10× |
| kv_holdout.csv | 25 | 1 | 31337 | ips2ra 884.73 ms | 590.44 ms | 552.95 ms | 1.50× | 1.60× | 1.07× |
| kv_holdout.csv | 25 | 4 | 271828 | ips2ra_par 261.88 ms | 170.55 ms | 161.72 ms | 1.54× | 1.62× | 1.05× |
| kv_holdout.csv | 25 | 4 | 31337 | ips2ra_par 263.38 ms | 167.66 ms | 166.44 ms | 1.57× | 1.58× | 1.01× |
| kv_narrow.csv | 19 | 1 | 20261221 | tag_gather 6.86 ms | not run | 5.51 ms | – | 1.24× | – |
| kv_narrow.csv | 19 | 1 | 9001 | tag_gather 8.38 ms | not run | 6.75 ms | – | 1.24× | – |
| kv_narrow.csv | 19 | 4 | 20261221 | tag_gather 3.00 ms | not run | 1.74 ms | – | 1.72× | – |
| kv_narrow.csv | 19 | 4 | 9001 | tag_gather 2.86 ms | not run | 1.83 ms | – | 1.57× | – |
| kv_narrow.csv | 25 | 1 | 20261221 | ips2ra 850.19 ms | not run | 549.23 ms | – | 1.55× | – |
| kv_narrow.csv | 25 | 1 | 9001 | ips2ra 831.72 ms | not run | 574.35 ms | – | 1.45× | – |
| kv_narrow.csv | 25 | 4 | 20261221 | ips2ra_par 249.16 ms | not run | 163.03 ms | – | 1.53× | – |
| kv_narrow.csv | 25 | 4 | 9001 | ips2ra_par 247.17 ms | not run | 163.52 ms | – | 1.51× | – |
