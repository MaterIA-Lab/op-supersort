rows=1246 verify_failures=0
| class | n | seed | fastest reference (ms) | dblock2 (ms) | speedup | dblock2_x (ms) | speedup | dblock (ms) | speedup | other references (ms) |
|---|---|---|---|---|---|---|---|---|---|---|
| ts | 16777216 | 161803 | xss 201.0 | 76.3 | 2.64× | 77.4 | 2.60× | 79.8 | 2.52× | vqsort 207.0, learned 275.5, pdq 368.7, rust_unstable 406.6, ips4o 439.9, rust_stable 647.7 |
| ts | 16777216 | 314159 | vqsort 214.5 | 78.3 | 2.74× | 80.6 | 2.66× | 78.7 | 2.73× | xss 218.6, learned 272.2, pdq 376.6, rust_unstable 390.9, ips4o 442.6, rust_stable 588.8 |
| ts | 67108864 | 161803 | xss 1102.6 | 320.5 | 3.44× | 331.0 | 3.33× | 325.7 | 3.38× | learned 1109.9, vqsort 1117.0, pdq 1595.2, rust_unstable 1631.8, ips4o 1950.8, rust_stable 2489.9 |
| ts | 67108864 | 314159 | vqsort 1020.9 | 303.5 | 3.36× | 297.0 | 3.44× | 321.6 | 3.17× | learned 1068.2, xss 1115.0, pdq 1525.7, ips4o 1786.0, rust_unstable 1851.6, rust_stable 2884.8 |
| ts6 | 16777216 | 161803 | xss 224.0 | 99.5 | 2.25× | 104.0 | 2.15× | 106.6 | 2.10× | vqsort 237.7, learned 288.7, rust_unstable 391.4, pdq 395.9, ips4o 455.8, rust_stable 600.7 |
| ts6 | 16777216 | 314159 | xss 199.2 | 94.0 | 2.12× | 92.6 | 2.15× | 100.9 | 1.97× | vqsort 216.9, learned 268.6, rust_unstable 348.0, pdq 395.1, ips4o 451.4, rust_stable 515.5 |
| ts6 | 67108864 | 161803 | xss 939.2 | 379.7 | 2.47× | 395.8 | 2.37× | 425.7 | 2.21× | vqsort 1005.8, learned 1172.2, pdq 1609.0, rust_unstable 1885.0, ips4o 1919.2, rust_stable 3071.2 |
| ts6 | 67108864 | 314159 | vqsort 1002.5 | 387.2 | 2.59× | 380.0 | 2.64× | 403.1 | 2.49× | xss 1004.0, learned 1142.5, pdq 1681.7, rust_unstable 1689.4, ips4o 1912.1, rust_stable 2609.5 |
| dup256 | 16777216 | 314159 | vqsort 94.1 | 117.1 | 0.80× | 138.6 | 0.68× | 190.2 | 0.49× | xss 110.6, pdq 148.0 |
| sorted95 | 16777216 | 314159 | xss 213.2 | 240.4 | 0.89× | 245.8 | 0.87× | 304.6 | 0.70× | vqsort 226.1, pdq 376.2 |
| tsheavy | 16777216 | 161803 | vqsort 225.9 | 138.9 | 1.63× | 135.6 | 1.67× | 313.6 | 0.72× | xss 233.1, learned 297.5, pdq 412.4, rust_unstable 418.6, ips4o 448.0, rust_stable 590.5 |
| tsheavy | 16777216 | 314159 | vqsort 205.2 | 132.2 | 1.55× | 130.1 | 1.58× | 279.7 | 0.73× | xss 213.0, learned 274.7, rust_unstable 386.5, pdq 396.7, ips4o 444.9, rust_stable 529.3 |
| tsheavy | 67108864 | 161803 | vqsort 1100.8 | 543.5 | 2.03× | 530.7 | 2.07× | 1420.2 | 0.78× | xss 1115.9, learned 1156.5, pdq 1684.5, ips4o 1891.0, rust_unstable 1914.8, rust_stable 2721.4 |
| tsheavy | 67108864 | 314159 | vqsort 1052.0 | 545.8 | 1.93× | 529.1 | 1.99× | 1331.4 | 0.79× | learned 1052.4, xss 1065.3, pdq 1700.3, rust_unstable 1859.2, ips4o 1867.0, rust_stable 2599.4 |
| tslate | 16777216 | 161803 | xss 198.2 | 135.6 | 1.46× | 135.1 | 1.47× | 294.9 | 0.67× | vqsort 224.0, learned 275.4, rust_unstable 398.3, pdq 408.6, ips4o 435.6, rust_stable 563.9 |
| tslate | 16777216 | 314159 | vqsort 209.0 | 139.7 | 1.50× | 132.5 | 1.58× | 295.3 | 0.71× | xss 214.3, learned 283.9, rust_unstable 376.6, pdq 401.3, ips4o 439.5, rust_stable 527.1 |
| tslate | 67108864 | 161803 | vqsort 932.8 | 547.0 | 1.71× | 532.5 | 1.75× | 1310.0 | 0.71× | xss 1011.8, learned 1068.0, pdq 1690.6, rust_unstable 1860.1, ips4o 1881.9, rust_stable 2962.4 |
| tslate | 67108864 | 314159 | learned 1058.6 | 554.4 | 1.91× | 555.3 | 1.91× | 1307.8 | 0.81× | xss 1079.3, vqsort 1102.6, pdq 1751.7, ips4o 1915.5, rust_unstable 1947.7, rust_stable 2941.1 |
| uniform | 16777216 | 314159 | vqsort 177.9 | 201.0 | 0.88× | 209.8 | 0.85× | 261.3 | 0.68× | xss 184.3, pdq 450.2 |
