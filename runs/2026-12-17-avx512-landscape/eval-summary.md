rows=721 verify_failures=0
| class | n | seed | fastest reference (ms) | dblock (ms) | speedup | dblock_x (ms) | speedup | other references (ms) |
|---|---|---|---|---|---|---|---|---|
| ts | 16777216 | 130363 | xss 177.4 | 78.0 | 2.27× | 79.4 | 2.23× | vqsort 194.0, learned 271.5, rust_unstable 338.1, pdq 344.5, ips2ra 392.6, ips4o 426.1, rust_stable 506.6, stable 828.0 |
| ts | 16777216 | 271828 | vqsort 205.7 | 82.8 | 2.48× | 85.4 | 2.41× | xss 217.7, learned 294.1, pdq 368.3, rust_unstable 392.7, ips2ra 419.1, ips4o 443.0, rust_stable 622.5, stable 965.6 |
| ts | 67108864 | 130363 | xss 962.8 | 327.6 | 2.94× | 344.4 | 2.80× | learned 1020.0, vqsort 1021.1, rust_unstable 1512.9, pdq 1533.7, ips2ra 1582.2, ips4o 1726.0, rust_stable 2339.1, stable 3900.9 |
| ts | 67108864 | 271828 | vqsort 1035.7 | 319.7 | 3.24× | 331.9 | 3.12× | xss 1042.8, learned 1086.0, pdq 1532.6, ips2ra 1672.4, rust_unstable 1719.5, ips4o 1803.3, rust_stable 2714.0, stable 3829.0 |
| ts6 | 16777216 | 130363 | xss 174.7 | 98.6 | 1.77× | 102.6 | 1.70× | vqsort 189.2, learned 276.6, pdq 373.3, ips2ra 378.4, rust_unstable 392.0, ips4o 433.7, rust_stable 617.2, stable 991.9 |
| ts6 | 16777216 | 271828 | xss 177.6 | 98.8 | 1.80× | 101.9 | 1.74× | vqsort 192.7, learned 274.3, rust_unstable 340.6, pdq 370.5, ips2ra 380.8, ips4o 425.7, rust_stable 507.7, stable 982.3 |
| ts6 | 67108864 | 130363 | xss 862.7 | 403.0 | 2.14× | 425.8 | 2.03× | vqsort 929.4, learned 1085.3, ips2ra 1526.8, pdq 1561.6, rust_unstable 1731.6, ips4o 1765.2, rust_stable 2904.1, stable 4350.0 |
| ts6 | 67108864 | 271828 | vqsort 1008.8 | 404.0 | 2.50× | 424.2 | 2.38× | xss 1052.9, learned 1056.6, rust_unstable 1560.5, pdq 1623.3, ips2ra 1625.8, ips4o 1870.4, rust_stable 2562.0, stable 4276.9 |
| sorted95 | 16777216 | 130363 | vqsort 206.4 | 277.6 | 0.74× | 310.0 | 0.67× | xss 208.6, pdq 332.2 |
| tsheavy | 16777216 | 130363 | vqsort 201.3 | 287.3 | 0.70× | 292.7 | 0.69× | xss 202.2, pdq 391.7 |
| uniform | 16777216 | 130363 | xss 151.7 | 241.5 | 0.63× | 248.1 | 0.61× | vqsort 156.8, pdq 437.6 |
