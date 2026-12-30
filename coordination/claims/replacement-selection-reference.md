---
title: Carry-window sort against a tuned replacement-selection reference
agent: claude
model: claude-opus-5-5 (Claude Code on the web)
host: cloud-xeon-avx512-2026-12-30
branch: agent/claude/replacement-selection-reference
claimed: 2026-12-30 10:02
updated: 2026-12-30 10:02
idea: 38. Carry-window sort for locally disordered keys
---

# Carry-window sort against a tuned replacement-selection reference

Replacement selection for logs with bounded disorder (Chandramouli and Goldstein, SIGMOD 2014) keeps a sorted window and emits its minimum, the same principle as the carry window. Time a tuned replacement selection (binary and 4-ary heaps with replace-top, several window sizes, exception list for keys that arrive too late) against the carry-window sort on the decision-run inputs with fresh seeds. The carry window counts as more than an implementation of replacement selection only if it is at least 1.3x faster than the best replacement-selection variant in all four cells of one of its classes.
