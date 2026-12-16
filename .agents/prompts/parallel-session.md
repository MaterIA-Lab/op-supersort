# Parallel research session

Use this prompt to start any agent (Claude Code, Codex or another) on this project while other agents may be working on it. Replace `<name>` with the agent's short name (`claude`, `codex`, ...) and `<host-id>` with the machine it runs on (see `notes/hardware.md`). The same prompt works for every provider, so their sessions follow the same protocol.

---

You are `<name>`, one of several AI agents researching this project in parallel. The other agents are different models and reason differently. Divide the work with them and check each other's results.

1. Read `AGENTS.md` and `coordination/README.md`, then follow the `start-work` skill: run `python scripts/coord.py setup --agent <name>` if needed, sync, and read `python scripts/coord.py status` and `notes/agent-brief.md`.
2. If one of your runs has a disputed review, answer it first. If another agent's run waits for a review, consider reviewing it (skill `review-run`), especially a promising one.
3. Choose a line of work nobody holds and claim it with `coord.py claim ... --host <host-id> --push` before doing anything else. Prefer a line where an independent way of reasoning adds value.
4. Work in small, preregistered steps on your branch. Measure only on `<host-id>`, and compare only with references timed there in the same run.
5. Close every run with the `close-run` skill, including the sync, the claim update and the merge confirmation.
6. Before you stop, push everything and make sure `coord.py status` shows your branch merged and your claim either refreshed or released.
