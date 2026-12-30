rows=1106 verify_failures=0
| class | n | seed | fastest reference (ms) | dblock2 (ms) | speedup | dblock3 (ms) | speedup | other references (ms) |
|---|---|---|---|---|---|---|---|---|
| ts | 16777216 | 141421 | pdq 412.9 | 235.1 | 1.76× | 234.4 | 1.76× | rust_unstable 436.1, ips2ra 443.8, xss 494.8, ips4o 502.1, vqsort 544.0, rust_stable 947.8 |
| ts | 16777216 | 577215 | rust_unstable 447.5 | 239.7 | 1.87× | 239.8 | 1.87× | pdq 453.6, ips2ra 474.8, ips4o 495.8, xss 532.2, vqsort 583.0, rust_stable 964.7 |
| ts | 67108864 | 141421 | ips2ra 1899.6 | 975.9 | 1.95× | 946.7 | 2.01× | pdq 1995.9, rust_unstable 2062.1, xss 2138.3, ips4o 2164.3, vqsort 2609.5, rust_stable 4610.5 |
| ts | 67108864 | 577215 | ips2ra 1987.4 | 1033.2 | 1.92× | 1035.6 | 1.92× | pdq 2001.3, rust_unstable 2244.6, ips4o 2327.4, xss 2408.2, vqsort 2968.3, rust_stable 4904.2 |
| ts6 | 16777216 | 141421 | ips2ra 437.0 | 260.1 | 1.68× | 263.3 | 1.66× | rust_unstable 443.7, pdq 462.6, xss 494.2, ips4o 502.8, vqsort 571.6, rust_stable 963.7 |
| ts6 | 16777216 | 577215 | ips2ra 481.8 | 279.0 | 1.73× | 279.5 | 1.72× | pdq 491.4, rust_unstable 497.7, ips4o 523.3, xss 527.1, vqsort 601.6, rust_stable 1143.1 |
| ts6 | 67108864 | 141421 | ips2ra 2007.8 | 1108.0 | 1.81× | 1072.9 | 1.87× | pdq 2096.1, rust_unstable 2116.2, ips4o 2203.9, xss 2263.5, vqsort 2779.7, rust_stable 4844.4 |
| ts6 | 67108864 | 577215 | ips2ra 1804.3 | 1063.6 | 1.70× | 1037.9 | 1.74× | pdq 1876.8, xss 1991.5, ips4o 2110.0, rust_unstable 2209.1, vqsort 2510.5, rust_stable 5287.4 |
| sorted95 | 16777216 | 577215 | ips2ra 332.5 | 522.5 | 0.64× | 694.9 | 0.48× | pdq 368.3, ips4o 389.9, xss 411.3, vqsort 497.8 |
| tsheavy | 16777216 | 141421 | xss 443.5 | 294.6 | 1.51× | 292.4 | 1.52× | pdq 444.8, rust_unstable 464.0, ips2ra 488.0, ips4o 489.4, vqsort 570.7, rust_stable 986.9 |
| tsheavy | 16777216 | 577215 | xss 454.0 | 309.0 | 1.47× | 295.3 | 1.54× | pdq 481.2, ips4o 522.5, rust_unstable 525.7, ips2ra 536.8, vqsort 568.3, rust_stable 1118.8 |
| tsheavy | 67108864 | 141421 | ips2ra 2032.9 | 1301.5 | 1.56× | 1265.6 | 1.61× | xss 2041.9, pdq 2127.1, ips4o 2207.8, rust_unstable 2347.0, vqsort 2588.9, rust_stable 5418.6 |
| tsheavy | 67108864 | 577215 | ips2ra 1904.5 | 1190.4 | 1.60× | 1188.5 | 1.60× | pdq 2014.2, ips4o 2112.5, xss 2181.9, rust_unstable 2378.0, vqsort 2551.6, rust_stable 5059.2 |
| tslate | 16777216 | 141421 | rust_unstable 457.6 | 304.9 | 1.50× | 307.5 | 1.49× | xss 492.8, pdq 494.9, ips2ra 498.6, ips4o 518.1, vqsort 594.7, rust_stable 949.4 |
| tslate | 16777216 | 577215 | pdq 459.6 | 310.0 | 1.48× | 311.2 | 1.48× | rust_unstable 482.1, xss 483.8, ips2ra 494.0, ips4o 497.5, vqsort 601.8, rust_stable 1006.0 |
| tslate | 67108864 | 141421 | ips2ra 1969.0 | 1204.5 | 1.63× | 1230.9 | 1.60× | pdq 2021.8, xss 2098.1, ips4o 2126.7, rust_unstable 2161.5, vqsort 2594.3, rust_stable 4867.6 |
| tslate | 67108864 | 577215 | pdq 2039.2 | 1219.1 | 1.67× | 1255.7 | 1.62× | ips2ra 2040.2, xss 2118.2, ips4o 2137.4, rust_unstable 2328.4, vqsort 2711.3, rust_stable 5024.8 |
| uniform | 16777216 | 577215 | xss 397.6 | 482.6 | 0.82× | 460.9 | 0.86× | ips2ra 434.4, vqsort 446.0, pdq 464.3, ips4o 519.2 |
