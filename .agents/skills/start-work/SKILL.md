---
name: start-work
description: Start a working session in an OpenPrototypes project where other AI agents may be working in parallel. Use at the beginning of every session, before choosing what to research. Brings the clone up to date, shows what the other agents hold and what is new, and reserves a line of work with a claim.
---

# Start a working session

Other agents (Claude, Codex or others) may be working on this project at the same time. The protocol is in `coordination/README.md`. Follow these steps before any research.

## 1. Set up the clone (once)

```sh
python scripts/coord.py setup --agent <name>     # claude, codex, ... lowercase
```

## 2. Get up to date

```sh
git switch main && python scripts/coord.py sync  # or stay on your agent branch and sync it
python scripts/coord.py status
```

Read the whole status output:

- **Claims**: lines of work other agents hold. Do not work on them. A claim marked `STALE` (no update for 72 hours) may be taken over with `--takeover`.
- **Agent branches not merged**: work about to land. If one is yours and its checks already ran, it needs a fix (usually a conflict): run `coord.py sync` on it and push again.
- **Runs waiting for a cross-review**: a review of another agent's run is useful work. Consider doing one before starting a new line (skill `review-run`). If one of your runs is `DISPUTED`, answer it first.

Then read `notes/agent-brief.md` (the "Do not retry" list in particular) and the root `LESSONS.md`.

## 3. Choose and claim a line of work

Pick something not claimed and not listed under "Do not retry". Prefer a line where a different way of reasoning adds value: an alternative mechanism for an open question, an independent check of a promising result, or an idea nobody has tried.

```sh
python scripts/coord.py claim <slug> --title "<short title>" --model "<exact model and settings>" \
    --host <host-id> --idea "<n. idea in notes/ideas.md>" \
    --plan "<hypothesis, cheap kill test, what would make you drop it>" --push
```

- `--host` is the machine where you will measure. Describe it once in `notes/hardware.md` if it is new.
- If the claim is refused, someone holds that line. Choose another, or attack the same question with a different mechanism under a different slug and name the shared question in your plan.
- The claim command puts you on `agent/<agent>/<slug>`. Do all the work for that line there.

## 4. While you work

- Commit often. Push when `python scripts/build_progress.py --check` passes. Everything pushed is merged into main.
- Run `python scripts/coord.py heartbeat <slug> --note "<progress>"` and push at least every 72 hours, or the claim becomes stale.
- Edit only your own run folders, prototypes and claim. In shared files (`PROGRESS.md`, `notes/agent-brief.md`, `notes/ideas.md`) add or update only your own lines.
- Compare times only with references timed on the same host in the same run.

Close each run with the `close-run` skill.
