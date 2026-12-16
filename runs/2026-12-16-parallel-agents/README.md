---
title: Coordination for agents working in parallel
date: 2026-12-16 15:00
verdict: setup
summary: Added claims, cross-reviews and a merge driver so that several AI agents (for example Claude and Codex) can run experiments at the same time without repeating work or causing merge conflicts in the shared progress files.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web)
agent: claude
host: none
cost: not captured
title_es: Coordinación para agentes que trabajan en paralelo
---

# Coordination for agents working in parallel

The project owner asked for several AI systems to research this project at the same time, so that different models with different reasoning can split the work and check each other. This run adds the infrastructure. It measures nothing about sorting.

## What was wrong before

- Every run rewrites the same files: `runs/index.json`, the generated tables in `PROGRESS.md` and `notes/agent-brief.md`, and the hand-written paragraphs above them. Two agents closing runs at the same time produced merge conflicts in all three files, so the automatic merge stopped and left the pull request for a human.
- Nothing told an agent that another agent was already working on an idea.
- The automatic merge merged each pull request without first merging the latest main. A branch based on an old main could leave the ledger missing a run.

## What was added

| Piece | What it does |
|---|---|
| [`coordination/README.md`](../../coordination/README.md) | The protocol: claims, branches, sync before closing, cross-review, hosts. |
| [`scripts/coord.py`](../../scripts/coord.py) | `setup`, `status`, `sync`, `claim`, `heartbeat`, `release`, `review`, `check`, and the git merge driver. Standard library only. |
| `.gitattributes` | Uses the merge driver for `runs/index.json`, `PROGRESS.md`, `notes/agent-brief.md` and `notes/ideas.md`. |
| [Auto-merge workflow](../../.github/workflows/agent-automerge.yml) | Merges the latest main into the branch, rebuilds the views, and merges one branch at a time. If main moves meanwhile, it starts again. |
| Skills `start-work`, `review-run`, updated `close-run` | The session flow for any agent. Codex reads them in `.agents/skills/`, Claude Code in `.claude/skills/`. |
| [`.agents/prompts/parallel-session.md`](../../.agents/prompts/parallel-session.md) | One prompt to start any agent on the same protocol. |
| `agent` and `host` in run front matter | Feed the review queue, and keep times compared only within one machine. [Hosts](../../notes/hardware.md) |

## How it was checked

I checked it in a local simulation, not on GitHub: a bare repository stood in for origin, there were two clones (`claude` and `codex`), and a script copied the merge job of the workflow.

- A second `claim` of the same slug was refused while the first was still only on an unmerged branch.
- Two agents each added a run and edited different hand-written sections of `PROGRESS.md` and `notes/agent-brief.md`, with different `Last updated` dates. **Without the driver**, merging their commits conflicted in `PROGRESS.md`, `notes/agent-brief.md` and `runs/index.json`. **With the driver**, the merge was clean. Main ended with both runs in the ledger, the later date, and `build_progress.py --check` passing.
- Both agents added a paragraph at the top of "Where we are". The driver kept both paragraphs.
- Both agents changed the same existing heading. A real conflict was reported, with instructions, and the merge was not completed.
- A commit added to the branch by the auto-merge followed by a local commit: the push was rejected, and `coord.py sync` merged both and the push succeeded.
- `review`, `heartbeat`, `release` and `check` behaved as documented. The status queue showed a disputed review to its author and an unreviewed run to the other agent.

Not checked: the GitHub-side behaviour of the workflow (job concurrency across branches, the retry when main moves, merging a pull request right after pushing a commit to it). The first parallel pushes will exercise it; watch the first few merges.
