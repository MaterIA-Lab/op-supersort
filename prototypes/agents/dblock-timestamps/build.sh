# Set LAB to the folder holding the pinned reference checkouts (see the run README).
g++ -O3 -march=native -std=c++17 -DNDEBUG -I$LAB/highway -I$LAB/x86-simd-sort/src -I$LAB/pdqsort -I$LAB/ips4o/include -I$LAB/ips2ra/include -I$LAB/LearnedSort/include bench.cpp $LAB/highway/build/libhwy_contrib.a $LAB/highway/build/libhwy.a -ltbb -lpthread -o bench
