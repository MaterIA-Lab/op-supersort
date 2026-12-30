---
title: Status review after seven weeks and session setup fix
date: 2026-12-30 08:40
verdict: setup
summary: No experiment has reached the repository since 30 November: the 13 scheduled Claude sessions of 17-29 December published nothing to GitHub and no relevant finding has been confirmed. Every candidate that first cleared 1.3× fell below it once a stronger reference was measured. Cloud sessions now register the coordination merge driver automatically.
model: Claude Opus 5.5 (claude-opus-5-5, Claude Code on the web)
agent: claude
host: none
cost: not captured
title_es: Revisión del estado tras siete semanas y arreglo de la configuración de sesión
---

# Status review after seven weeks and session setup fix

The project owner asked whether anything had been left uncommitted since 16 December. They also asked for the setup to be ready for further work, for the website to show progress correctly, and for an assessment of whether the project is worth continuing. This run measures nothing about sorting.

## What was checked

| Item | Result |
|---|---|
| Uncommitted or unpushed work since 16 December | None in the GitHub repository. The cloud clone was clean, no stash existed, and no `agent/*` branch held commits that `main` lacks. The only branch with commits not in `main` is `agent/project-setup` from 12 November, which the repository reset superseded. Work kept only on a local machine (for example in the Git-ignored `lab/`) cannot be seen from a cloud session. |
| Run ledger and coordination files | `build_progress.py --check` and `coord.py check` passed on `main` at `ea1e560`: 37 runs. |
| Data behind the website | The OpenPrototypes root repository points its `projects/op-supersort` submodule at `ea1e560`, the current `main`. Its `projects.json` lists 37 runs (5 promising, 23 failed, 6 diagnostic, 3 setup), with the 16 December run as the latest. The daily submodule sync at 04:00 UTC will pick up this run. |
| The website itself | Not verified. `openprototypes.materiacore.com` is outside this cloud session's allowed network domains, and the website's source is not in either repository. |
| CI | Every auto-merge run succeeded. Each merge also leaves two failed runs, of "Progress check" and "Secret scan", triggered by the `pull_request` event. They have zero jobs and last about two seconds. They start after the pull request has already merged and do not block anything. Their cause was not diagnosed because the API returns no job logs for them. |

## What was changed

- `.claude/settings.json`: the SessionStart hook now runs `coord.py setup` before `coord.py status`, and sets the agent name `claude` when the clone has none. Each cloud session starts from a fresh clone, so the merge driver from the [parallel-agents run](../2026-12-16-parallel-agents/README.md) was never registered there and the hook only printed a warning. The two steps are in one command because hooks in the same group can run in parallel. An agent name that is already set is kept.

## Assessment for the owner

**Activity.** Research ran from 12 to 30 November: 34 research runs, mostly by Codex (GPT-6.x Sol models) on the Ryzen 7 5800X, with Linux reproductions on GitHub-hosted runners. Since 30 November, no experiment has reached the repository. The scheduled Claude routine "SuperSort Daily" ran every day from 16 to 29 December, and the scheduler marked each run as completed. Only the 16 December session published anything: the coordination run. From 17 to 29 December GitHub recorded no push, branch, pull request or workflow run from any of the 13 daily sessions (checked through the branches, pulls, actions runs and repository events APIs). Whatever those sessions did stayed in their temporary cloud containers, which are discarded when a session ends. Their transcripts are visible only in the Claude app, not from another session. The repository therefore holds no research evidence from the last two weeks. That is a publication failure of the routine, not evidence that no work was attempted.

**Result against the goal.** No relevant finding (≥1.3× against the strongest reference, on fresh inputs) has been confirmed. Twenty-three runs failed their gate. The pattern repeats across ideas: a candidate clears 1.3× against the references first chosen, and the gain disappears when a stronger reference is built.

| Line | First result | After a stronger reference |
|---|---|---|
| Direct span moves for key corrections | 1.81–2.10× | 1.004–1.137× with a cache-buffered merge ([decision](../2026-11-24-key-correction-decision/README.md)) |
| Cyclic byte slots for rolling argsort | 1.568–1.678× | 0.971–1.048× against compact AVX2 age tags ([audit](../2026-11-30-rolling-slot-audit/README.md)) |
| Leaving common payload lines in place | 1.671–1.840× | 0.964–1.022× against sparse placement controls ([screen](../2026-11-30-sparse-payload-stripes/README.md)) |

That the controls kept getting stronger shows good method, and these negative results are the main output so far. On the important classes named in `GOAL.md` (random keys, records sorted by key, large arrays), nothing has come close. The prior research reached the same conclusion for random 32-bit keys against vqsort.

**What is still open.**

1. *Scoring the window while writing its indices* (idea 15a): 1.495–1.581× on the Ryzen and 1.228–1.272× on two Linux runners. That was against the full-index reference, before the compact age-tag reference existed. It has not been re-measured against compact age tags with the score fused in the same way. This is the cheapest decisive test available. Given the audit above, it will most likely fall below 1.3×. It is also a narrow workload: rolling argsort of 32-key windows.
2. *Page remapping for already-ordered disjoint batches*: ≥1.5× against copying into a fresh output, in seven of eight GH Archive pairs. This assembles two ranges that are already in order rather than sorting them. Against a reusable output buffer it cleared 1.5× only where nearly every page lined up.

**The website's counts.** The page shows "5 promising". Of these, the [key-correction](../2026-11-23-key-correction-spans/README.md) and [cyclic-slot](../2026-11-29-rolling-slot-state/README.md) runs were later closed by stronger references, so the count overstates what is open. Run verdicts are left as recorded. Changing another agent's run is outside this run's scope. Marking a run as superseded on the website would need a ledger field, which is the owner's decision.

**Recommendation.** The odds of a ≥1.5× finding on an important class look low on the evidence so far. If the project continues, a bounded plan makes the decision explicit:

1. Run the idea 15a re-audit against compact age tags first. It costs one run and closes or confirms the only open lead near the gate.
2. Then give a fixed number of runs, for example five to ten, to mechanisms that target the important classes directly rather than niche contracts. Each run is compared from the start against the strongest known reference (vqsort, IPS4o or IPS2Ra, x86-simd-sort), so that its first result is not inflated by a weak baseline.
3. If none clears 1.3× against those references on fresh inputs, write `SUMMARY.md` and close the project with its catalogue of negative results.

Spending has not been recorded in any run (`cost: not captured` throughout), so the cost of continuing cannot be estimated from the repository.
