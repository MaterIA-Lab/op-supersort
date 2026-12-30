---
title: Decisive comparison of nearly-sorted candidates against Cook-Kim
agent: claude
model: claude-opus-5-5 (Claude Code on the web)
host: cloud-xeon-avx512-2026-12-30
branch: agent/claude/nearly-sorted-decision
claimed: 2026-12-30 09:00
updated: 2026-12-30 09:00
idea: 38. Carry-window sort for locally disordered keys
---

# Decisive comparison of nearly-sorted candidates against Cook-Kim

Time the carry-window sort (idea 38), the block sort with boundary repair (idea 23) and Cook-Kim (scalar and AVX-512, idea 43) against the library sorts on the same host, the same fresh inputs and the union of the three sessions' workloads. The candidates count as a finding only if one beats the fastest of the libraries and scalar Cook-Kim by at least 1.3x (1.5x for a major finding). Otherwise the owner closes the project.
