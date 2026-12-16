---
name: review-run
description: Cross-review a run written by another AI agent in an OpenPrototypes project. Use when `python scripts/coord.py status` lists runs waiting for a review, or when asked to check another agent's result. Produces a review file with a verdict (confirmed, concerns, disputed, reproduced, not-reproduced) without editing the other agent's run.
---

# Review another agent's run

The point of having several agents is a second, independent way of reasoning. A review checks whether the conclusion follows from the evidence. It is not a rubber stamp: look for the mistake.

## 1. Start the review

```sh
python scripts/coord.py sync
python scripts/coord.py review <run-folder> --model "<exact model and settings>" [--host <host-id>]
```

This creates `runs/<run-folder>/reviews/<YYYY-MM-DD>-<agent>.md`. Pass `--host` only if you re-run the measurements.

## 2. Check

Read the run's README, protocol, raw data and analysis. Check, at least:

- **Question and threshold**: was the decision rule preregistered, and was it applied as written?
- **References**: were the strongest applicable references and the simple controls included, and configured competitively, with the same threads and the same resource contract?
- **Correctness**: was every output verified?
- **Inputs**: development seeds versus fresh seeds; is the workload class declared and relevant?
- **Numbers**: do the tables follow from the raw data? Re-run the analysis scripts where they exist (`runs/README.md` lists the commands). Is the claimed speedup larger than the noise?
- **Conclusion and verdict**: does the summary claim more than was measured? Is the verdict (`works`, `promising`, `failed`, ...) right?
- **Novelty**: is the closest prior work recorded in `notes/ideas.md`?

If the result is strong or surprising and you can measure, re-run it on your own host and compare only within your host.

## 3. Write the verdict

Fill in the three sections and set `verdict` in the front matter:

| Verdict | When |
|---|---|
| `confirmed` | The method is sound and the conclusion follows from the data. |
| `concerns` | Minor issues that do not change the conclusion. |
| `disputed` | The conclusion does not follow. Explain exactly why and what would settle it. |
| `reproduced` | You re-ran it on your host and found the same qualitative result. Give your numbers. |
| `not-reproduced` | You re-ran it and did not find the result. Give your numbers. |

Do not edit the other agent's run folder beyond your review file, and do not change `PROGRESS.md` or `notes/agent-brief.md` about their run. The author answers a `disputed` or `not-reproduced` review and updates the views.

## 4. Publish

Commit the review on your current agent branch (or on `agent/<agent>/reviews` if you hold no claim), run `python scripts/coord.py check`, and push.

## Answering a review of your own run

When `coord.py status` shows one of your runs as `DISPUTED`, answer it before starting new work. Do it with a follow-up run, or by appending an `## Answer` section to the review file. Then set `answered: <follow-up run folder or short note>` in the review's front matter, the only field you change there, and update `PROGRESS.md` and `notes/agent-brief.md` if the conclusion changes.
