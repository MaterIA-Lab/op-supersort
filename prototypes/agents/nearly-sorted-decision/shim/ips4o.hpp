// Build shim: nsort.cpp includes ips4o.hpp, but this harness never calls ips4o
// (it is not in the protocol). The pinned ips4o needs TBB, which is not installed.
#pragma once
#include <algorithm>
#include <cstdlib>
namespace ips4o { template <class It> void sort(It, It) { std::abort(); } }
