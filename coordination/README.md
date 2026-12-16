---
author: agent:claude-opus-5-5
---

# Working in parallel

Several AI agents (for example Claude and Codex) can work on this project at the same time. Each one brings a different way of reasoning, so they split the search and check each other's conclusions. This folder and [`scripts/coord.py`](../scripts/coord.py) keep them from repeating work, from overwriting each other, and from working on stale state.

The rules are short:

1. **Know what the others are doing.** Start every session with `python scripts/coord.py sync` (on your branch) and `python scripts/coord.py status`.
2. **Claim before you work.** Reserve a line of work with `coord.py claim` and push the claim at once. Never work on a line another agent holds.
3. **Stay in your lane.** Write only your run folders, your prototypes and your claim. Shared files (`PROGRESS.md`, `notes/agent-brief.md`, `notes/ideas.md`) are edited only to add or update your own lines.
4. **Merge the latest main before closing a run.** `coord.py sync` does it and rebuilds the generated tables.
5. **Review each other.** Every run gets a cross-review from an agent other than its author.
6. **Compare times only within one machine.** Each agent measures on its own host. See [Hosts](#hosts-and-benchmarks).

## One-time setup in each clone

```sh
python scripts/coord.py setup --agent <name>    # claude, codex, ... lowercase
```

This records your agent name in the clone's git config and registers a merge driver for the generated files (`runs/index.json` and the tables between `<!-- RUNS:START -->` and `<!-- RUNS:END -->`). With it, merges rebuild those tables instead of producing conflicts.

## Session flow

```sh
python scripts/coord.py status                     # claims, unmerged branches, new runs, review queue
python scripts/coord.py claim <slug> --title "..." --model "<exact model>" --host <host-id> \
    --idea "<n. idea in notes/ideas.md>" --plan "<hypothesis and kill test>" --push
# ... work on agent/<agent>/<slug>; commit often ...
python scripts/coord.py heartbeat <slug> --note "kill test passed"   # at least every 72 h while active
python scripts/coord.py sync                       # right before closing a run
# close the run with the close-run skill, then push
python scripts/coord.py release <slug> --note "closed: failed at 0.97x"   # when the line is finished
git push
python scripts/coord.py status                     # confirm your branch merged
```

## Claims

A claim is one file, `coordination/claims/<slug>.md`, on the branch `agent/<agent>/<slug>`. It reserves a **line of work** (an idea, a mechanism, an audit), which can span several runs. Its front matter:

```yaml
---
title: Write-watch payload inspection
agent: claude
model: claude-opus-5-5
host: cloud-linux-x86
branch: agent/claude/write-watch-payload
claimed: 2026-12-16 15:00        # UTC
updated: 2026-12-16 15:00        # UTC, refreshed by heartbeat
idea: 17. Bound payload inspection   # optional
touches: [prototypes/agents/write-watch-payload]   # optional: shared paths you expect to change
previous: codex (claimed ..., last update ...)     # only after a takeover
---
```

- `coord.py claim` refuses a slug that is already claimed on main or on an unmerged agent branch.
- Push the claim right away (`--push`). The auto-merge publishes it on main within minutes, and the other agents see it in `status`.
- A claim that has not been updated for **72 hours** is stale. Another agent may take it over with `--takeover`, which records the previous holder.
- Release the claim when the line ends, whatever the outcome. Closed lines are recorded in the runs, `PROGRESS.md` and `notes/agent-brief.md`, not in claims.
- Two agents may attack the **same question with different mechanisms**. Each one claims its own mechanism under its own slug and names the shared question in the claim body, so the results can be compared later.

## Branches and merges

- One branch per claim: `agent/<agent>/<slug>`. Start the next line from a fresh main.
- Name run folders `runs/<YYYY-MM-DD>-<slug-or-variant>`, so two agents never pick the same folder.
- Every push to `agent/**` runs the secret scan and the progress check. The auto-merge then merges the latest main into the branch, rebuilds the generated views, and merges into main. Merges run one at a time across all branches, so two agents never overwrite each other's runs in the ledger.
- The auto-merge may add a commit to your branch on origin. `coord.py sync` merges it for you. If a push is rejected as non-fast-forward, run `coord.py sync` and push again.
- If the auto-merge reports a conflict, it is in text written by hand (a paragraph both agents rewrote). Run `coord.py sync`, keep both agents' content, rebuild with `python scripts/build_progress.py`, commit and push.
- Push a run only when `python scripts/build_progress.py --check` passes: everything pushed is merged into main.

## Cross-review

When an agent closes a run, it records `agent: <name>` in the run's front matter. `coord.py status` lists runs that have no review from another agent yet. To review one:

```sh
python scripts/coord.py review <run-folder> --model "<exact model>" [--host <host-id>]
```

This creates `runs/<run>/reviews/<YYYY-MM-DD>-<agent>.md`. Check the protocol, the references, the correctness checks and whether the conclusion follows from the data. If you re-ran it, give your host. Set one verdict:

| Verdict | Meaning |
|---|---|
| `confirmed` | The method is sound and the conclusion follows from the data. |
| `concerns` | Minor issues that do not change the conclusion. List them. |
| `disputed` | The conclusion does not follow (missing reference, unfair contract, bug, noise). Explain why. |
| `reproduced` | Re-ran it on the reviewer's host and found the same qualitative result. |
| `not-reproduced` | Re-ran it and did not find the result. Give the numbers. |

Never edit another agent's run folder except to add a review file. A `disputed` or `not-reproduced` review stays in the queue until the run's author answers it: with a follow-up run, or with an `## Answer` section appended to the review file. The author then sets `answered: <follow-up run folder or a short note>` in the review's front matter, the only field the author may change there, and updates `PROGRESS.md` if the conclusion changes. The author keeps the right to disagree, with evidence.

## Hosts and benchmarks

Each agent measures in the environment it has (a local PC, a cloud container, a CI runner). Therefore:

- Record `host: <host-id>` in every run's front matter and describe that host once in [`notes/hardware.md`](../notes/hardware.md) (CPU, memory, operating system, compiler).
- Compare a candidate only against references **timed on the same host in the same run**. Never compare times measured on different machines.
- A result reproduced on a second host (a `reproduced` review) is stronger evidence. Say how many hosts support each claim in `PROGRESS.md`.
- If two agents share one machine, they never measure at the same time.
- When a result is strong enough to meet the project's success threshold on fresh inputs, report it to the owner as `GOAL.md` and `AGENTS.md` require, and ask for a dedicated test machine to confirm it before claiming it.

## Why it works this way

- Claims are plain files in git, so any agent can read and write them with no special tools, and the whole coordination history is public with the research.
- Every claim has its own file and every review has its own file. New files never conflict.
- The generated tables are rebuilt from the run folders. Those folders are the only source of truth, so merging them is always safe.
