rows=833 verify_failures=0
| class | n | seed | fastest reference (ms) | pdblock (ms) | speedup | other references (ms) |
|---|---|---|---|---|---|---|
| u64 ts | 67108864 | 1414213 | vq4merge 382.1 | 83.2 | 4.59× | ips2ra_par 443.0, ips4o_par 448.6, gnu_par 683.6, pstl_par 831.8, vqsort 951.8 |
| kv ts | 67108864 | 1414213 | ips2ra_par 515.9 | 255.7 | 2.02× | ips4o_par 582.7, vq4merge 875.0, gnu_par 972.9, pstl_par 1183.4, vqsort 2261.7 |
| u64 ts | 67108864 | 2718281 | vq4merge 344.8 | 81.7 | 4.22× | ips2ra_par 421.2, ips4o_par 447.2, gnu_par 623.4, pstl_par 772.5, vqsort 878.0 |
| kv ts | 67108864 | 2718281 | ips2ra_par 501.8 | 255.1 | 1.97× | ips4o_par 584.9, vq4merge 897.3, gnu_par 979.0, pstl_par 1218.2, vqsort 2392.7 |
| kv ts6 | 67108864 | 1414213 | ips2ra_par 532.7 | 272.1 | 1.96× | ips4o_par 591.2, vq4merge 875.0, gnu_par 1141.4, pstl_par 1353.6, vqsort 2420.0 |
| u64 ts6 | 67108864 | 1414213 | vq4merge 391.7 | 99.2 | 3.95× | ips2ra_par 449.3, ips4o_par 459.7, gnu_par 833.6, vqsort 950.1, pstl_par 976.5 |
| u64 ts6 | 67108864 | 2718281 | vq4merge 389.1 | 99.3 | 3.92× | ips2ra_par 433.8, ips4o_par 450.3, gnu_par 794.7, vqsort 965.9, pstl_par 977.5 |
| kv ts6 | 67108864 | 2718281 | ips2ra_par 524.7 | 268.4 | 1.96× | ips4o_par 589.6, vq4merge 863.2, gnu_par 1140.9, pstl_par 1324.2, vqsort 2564.6 |
| u64 tsheavy | 67108864 | 1414213 | vq4merge 400.4 | 143.1 | 2.80× | ips2ra_par 467.2, ips4o_par 472.6, pstl_par 868.2, vqsort 948.7, gnu_par 1068.0 |
| kv tsheavy | 67108864 | 1414213 | ips2ra_par 584.3 | 318.8 | 1.83× | ips4o_par 591.4, vq4merge 848.0, pstl_par 1214.6, gnu_par 1422.8, vqsort 2490.5 |
| u64 tsheavy | 67108864 | 2718281 | vq4merge 388.0 | 137.7 | 2.82× | ips4o_par 454.3, ips2ra_par 459.4, pstl_par 832.5, vqsort 878.6, gnu_par 1048.7 |
| kv tsheavy | 67108864 | 2718281 | ips2ra_par 572.1 | 315.5 | 1.81× | ips4o_par 581.5, vq4merge 885.9, pstl_par 1213.7, gnu_par 1413.7, vqsort 2545.8 |
| kv tslate | 67108864 | 1414213 | ips2ra_par 559.8 | 319.9 | 1.75× | ips4o_par 632.0, vq4merge 918.8, gnu_par 1189.8, pstl_par 1198.4, vqsort 2536.6 |
| u64 tslate | 67108864 | 1414213 | vq4merge 377.4 | 140.6 | 2.68× | ips2ra_par 462.1, ips4o_par 469.2, pstl_par 825.8, gnu_par 863.7, vqsort 926.7 |
| kv tslate | 67108864 | 2718281 | ips2ra_par 598.9 | 326.7 | 1.83× | ips4o_par 635.9, vq4merge 921.5, gnu_par 1214.7, pstl_par 1222.5, vqsort 2578.0 |
| u64 tslate | 67108864 | 2718281 | vq4merge 385.0 | 145.4 | 2.65× | ips4o_par 473.5, ips2ra_par 474.1, pstl_par 838.9, gnu_par 848.9, vqsort 989.8 |
| u64 uniform | 67108864 | 2718281 | ips2ra_par 403.1 | 887.9 | 0.45× | vq4merge 438.1, ips4o_par 496.8, vqsort 766.1, gnu_par 1448.9, pstl_par 1881.5 |
