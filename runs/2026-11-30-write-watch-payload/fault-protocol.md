# Registered first-write diagnostic

Author: agent:gpt-6.2-sol. Registered after the sort screen and before
implementing or measuring this diagnostic.

Pre-touch ordinary and write-watch VirtualAlloc regions of 32 and
128 MiB. For every trial, write one 64-bit word to each 4 KiB page and
flush that cache line before timing the test pass. On the tracked
region, either reset tracking to make it the first tracked store, or
reset and then complete one marking pass before flushing. The
ordinary region uses the same cached write schedule.

Pin the same logical CPU as the sort. Time the volatile stores and
memory fence after separately obtaining the process
[`PageFaultCount`](https://learn.microsoft.com/en-us/windows/win32/psapi/process-memory-usage-information).
Obtain the new counter immediately after the timed pass. Check the
resulting value on every page. Run one warm-up and five measured
rounds with shuffled trial order per size. Keep this diagnostic
outside the sort gate. It measures the first tracked write on this
Windows build, including any process page faults during the probe.
