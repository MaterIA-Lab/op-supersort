#!/usr/bin/env python3
"""Coordinate several AI agents (Claude, Codex or others) working on this project in parallel.

The protocol is described in coordination/README.md. In short: reserve a line of work before
starting it (a claim), work on its own branch agent/<agent>/<slug>, merge the latest main
before closing a run, and review the runs of the other agents.

Usage:
    python scripts/coord.py setup --agent NAME     # once per clone: your agent name and the merge driver
    python scripts/coord.py status                 # what the other agents are doing; what is new on main
    python scripts/coord.py sync                   # merge the latest main into your branch, regenerate views
    python scripts/coord.py claim SLUG --title T   # reserve a line of work on agent/<agent>/<slug>
    python scripts/coord.py heartbeat SLUG         # show that a claim you hold is still alive
    python scripts/coord.py release SLUG           # end a claim (finished, paused or abandoned)
    python scripts/coord.py review RUN             # start a cross-review of another agent's run
    python scripts/coord.py check                  # validate claim and review files (CI runs this)

`merge-driver` is called by git; do not run it yourself.

Standard library only. Python 3.9 or later.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import build_progress as bp  # noqa: E402  (same folder; provides the front matter parser)

CLAIMS = "coordination/claims"
STALE_HOURS = 72
RECENT_BRANCH_DAYS = 21
DRIVER = "op-progress"
GENERATED = ("runs/index.json", "PROGRESS.md", "notes/agent-brief.md")  # rebuilt after a merge
SHARED = (*GENERATED, "notes/ideas.md")  # files merged by the driver (see .gitattributes)
SKILLS_MIRROR = ".claude/skills"
NAME_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,60}$")
TIME_RE = re.compile(r"^\d{4}-\d{2}-\d{2} \d{2}:\d{2}$")
UPDATED_RE = re.compile(r"^(_Last updated: )(.*?)(\._)$", re.M)
DATE_ONLY_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
CLAIM_REQUIRED = ("title", "agent", "model", "host", "branch", "claimed", "updated")
CLAIM_OPTIONAL = ("idea", "touches", "previous")
REVIEW_REQUIRED = ("run", "reviewer", "model", "host", "date", "verdict")
REVIEW_OPTIONAL = ("answered",)  # set by the run's author: the follow-up run or a short note
REVIEW_VERDICTS = ("pending", "confirmed", "concerns", "disputed", "reproduced", "not-reproduced")


class Fail(Exception):
    """A user-facing error: printed without a traceback."""


# --------------------------------------------------------------------------- helpers


def run(*cmd: str, check: bool = True, timeout: float | None = None) -> subprocess.CompletedProcess:
    try:
        res = subprocess.run(list(cmd), cwd=ROOT, capture_output=True, text=True,
                             encoding="utf-8", errors="replace", timeout=timeout)
    except subprocess.TimeoutExpired as exc:
        raise Fail(f"timed out: {' '.join(cmd)}") from exc
    if check and res.returncode != 0:
        raise Fail(f"failed: {' '.join(cmd)}\n{res.stderr.strip() or res.stdout.strip()}")
    return res


def git(*args: str, check: bool = True, timeout: float | None = None) -> str:
    return run("git", *args, check=check, timeout=timeout).stdout


def now() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d %H:%M")


def parse_time(text: str) -> dt.datetime | None:
    try:
        return dt.datetime.strptime(str(text), "%Y-%m-%d %H:%M").replace(tzinfo=dt.timezone.utc)
    except ValueError:
        return None


def hours_since(text: str) -> float | None:
    t = parse_time(text)
    return None if t is None else (dt.datetime.now(dt.timezone.utc) - t).total_seconds() / 3600


def age(text: str) -> str:
    h = hours_since(text)
    if h is None:
        return "unknown age"
    return f"{h:.0f} h ago" if h < 48 else f"{h / 24:.0f} days ago"


def front_matter(text: str) -> dict:
    """Parse a '---' front matter block with the same rules as build_progress.py."""
    lines = text.splitlines()
    if not lines or lines[0].strip() != "---":
        return {}
    data = {}
    for line in lines[1:]:
        if line.strip() == "---":
            break
        body = line.split(" #", 1)[0].rstrip()
        if ":" in body and not body.lstrip().startswith("#"):
            key, value = body.split(":", 1)
            data[key.strip()] = bp.parse_value(value)
    return data


def render_front_matter(data: dict) -> str:
    out = ["---"]
    for key, value in data.items():
        if isinstance(value, list):
            value = "[" + ", ".join(value) + "]"
        out.append(f"{key}: {value}")
    out.append("---")
    return "\n".join(out)


def base_branch() -> str:
    ref = git("symbolic-ref", "--short", "refs/remotes/origin/HEAD", check=False).strip()
    return ref.split("/", 1)[1] if ref.startswith("origin/") else "main"


def current_branch() -> str:
    return git("rev-parse", "--abbrev-ref", "HEAD").strip()


def ref_exists(ref: str) -> bool:
    return run("git", "rev-parse", "--verify", "--quiet", ref, check=False).returncode == 0


def is_ancestor(a: str, b: str) -> bool:
    return run("git", "merge-base", "--is-ancestor", a, b, check=False).returncode == 0


def show(ref: str, path: str) -> str | None:
    res = run("git", "show", f"{ref}:{path}", check=False)
    return res.stdout if res.returncode == 0 else None


def ls(ref: str, path: str) -> list[str]:
    out = git("ls-tree", "-r", "--name-only", ref, "--", path, check=False)
    return [p for p in out.splitlines() if p]


def fetch(timeout: float = 60) -> bool:
    try:
        run("git", "fetch", "--prune", "origin", timeout=timeout)
        return True
    except Fail as exc:
        print(f"! Could not fetch from origin; showing the last known state. ({exc})")
        return False


def agent_name(args) -> str:
    name = getattr(args, "agent", None) or git("config", "--get", "op.agent", check=False).strip()
    if not name:
        raise Fail("Unknown agent name. Run once: python scripts/coord.py setup --agent <name> "
                   "(for example claude or codex).")
    if not NAME_RE.match(name):
        raise Fail(f"Agent name '{name}' must be lowercase letters, digits and hyphens.")
    return name


def require_clean() -> None:
    dirty = git("status", "--porcelain", "--untracked-files=no").strip()
    if dirty:
        raise Fail("Your working tree has uncommitted changes. Commit or stash them first:\n" + dirty)


def driver_configured() -> bool:
    return bool(git("config", "--get", f"merge.{DRIVER}.driver", check=False).strip())


def configure_driver() -> None:
    python = Path(sys.executable).as_posix()
    git("config", f"merge.{DRIVER}.name", "OpenPrototypes shared progress files")
    git("config", f"merge.{DRIVER}.driver", f'"{python}" scripts/coord.py merge-driver %O %A %B %P')


def commit(paths: list[str], message: str) -> bool:
    git("add", "-A", "--", *paths)
    if run("git", "diff", "--cached", "--quiet", check=False).returncode == 0:
        return False
    git("commit", "-m", message)
    return True


def regenerate() -> bool:
    """Rebuild the generated views. Returns False if a run's front matter is invalid."""
    res = run(sys.executable, "scripts/build_progress.py", check=False)
    if res.returncode != 0:
        print(res.stdout + res.stderr)
        print("! The progress views were not regenerated. Fix the front matter above, then run "
              "python scripts/build_progress.py.")
        return False
    run(sys.executable, "scripts/sync_skills.py")
    return True


# --------------------------------------------------------------------------- claims


def claim_path(slug: str) -> str:
    return f"{CLAIMS}/{slug}.md"


def claims_at(ref: str) -> dict[str, dict]:
    found = {}
    for path in ls(ref, CLAIMS):
        if not path.endswith(".md") or path.endswith("README.md"):
            continue
        text = show(ref, path) or ""
        found[Path(path).stem] = {"path": path, **front_matter(text)}
    return found


def unmerged_agent_branches(base_ref: str) -> list[tuple[str, str, str]]:
    """(remote ref, last commit time, subject) for agent branches not merged into base."""
    out = git("for-each-ref", "--sort=-committerdate",
              "--format=%(refname:short)\t%(committerdate:iso-strict)\t%(subject)", "refs/remotes/origin/agent/")
    result = []
    cutoff = dt.datetime.now(dt.timezone.utc) - dt.timedelta(days=RECENT_BRANCH_DAYS)
    for line in out.splitlines():
        ref, when, subject = (line.split("\t") + ["", ""])[:3]
        try:
            stamp = dt.datetime.fromisoformat(when)
        except ValueError:
            continue
        if stamp < cutoff or is_ancestor(ref, base_ref):
            continue
        result.append((ref, stamp.astimezone(dt.timezone.utc).strftime("%Y-%m-%d %H:%M"), subject))
    return result


def pending_claims(base_ref: str, skip_ref: str | None = None) -> dict[str, dict]:
    """Claims that exist on an unmerged agent branch but not yet on base."""
    on_base = set(claims_at(base_ref))
    pending = {}
    for ref, _, _ in unmerged_agent_branches(base_ref):
        if ref == skip_ref:
            continue
        for slug, claim in claims_at(ref).items():
            if slug not in on_base:
                pending[slug] = {**claim, "pending_on": ref}
    return pending


def is_stale(claim: dict) -> bool:
    h = hours_since(claim.get("updated", ""))
    return h is None or h > STALE_HOURS


# --------------------------------------------------------------------------- commands


def cmd_setup(args) -> None:
    configure_driver()
    print(f"Merge driver '{DRIVER}' registered for: {', '.join(SHARED)}")
    if args.agent:
        if not NAME_RE.match(args.agent):
            raise Fail("Agent name must be lowercase letters, digits and hyphens (for example claude or codex).")
        git("config", "op.agent", args.agent)
        print(f"Agent name for this clone: {args.agent}")
    elif not git("config", "--get", "op.agent", check=False).strip():
        print("No agent name yet. Set it with: python scripts/coord.py setup --agent <name>")


def cmd_status(args) -> None:
    online = fetch(timeout=20 if args.hook else 60)
    base = base_branch()
    base_ref = f"origin/{base}"
    if not ref_exists(base_ref):
        raise Fail(f"{base_ref} not found. Is 'origin' configured?")
    me = git("config", "--get", "op.agent", check=False).strip() or None
    branch = current_branch()

    print(f"# Coordination status ({now()} UTC{'' if online else ', offline'})")
    print(f"You: {me or 'unknown agent (run: python scripts/coord.py setup --agent <name>)'} on {branch}")
    if not driver_configured():
        print("! The merge driver is not registered. Run: python scripts/coord.py setup")

    # 1. Is this clone up to date?
    behind = int(git("rev-list", "--count", f"HEAD..{base_ref}").strip() or 0)
    if behind:
        mine = {Path(p).parent.name for p in ls("HEAD", "runs") if p.endswith("/README.md")}
        new = sorted({Path(p).parent.name for p in ls(base_ref, "runs") if p.endswith("/README.md")} - mine)
        print(f"\n! {base} has {behind} commit(s) you do not have"
              + (f", including {len(new)} new run(s): {', '.join(new)}" if new else "")
              + ".\n  Run: python scripts/coord.py sync")
    else:
        print(f"\nYour branch includes the latest {base}.")

    # 2. Claims
    claims = claims_at(base_ref)
    pending = pending_claims(base_ref)
    print("\n## Claims (lines of work reserved by an agent)")
    if not claims and not pending:
        print("None. Nobody has reserved a line of work.")
    for slug, c in sorted(claims.items()):
        flag = "  STALE: may be taken over with --takeover" if is_stale(c) else ""
        print(f"- {slug}: {c.get('title', '?')} | {c.get('agent', '?')} on {c.get('host', '?')} "
              f"| updated {age(c.get('updated', ''))}{flag}")
    for slug, c in sorted(pending.items()):
        print(f"- {slug}: {c.get('title', '?')} | {c.get('agent', '?')} | not merged yet ({c['pending_on']})")

    # 3. Agent branches waiting to merge
    branches = unmerged_agent_branches(base_ref)
    print(f"\n## Agent branches not merged into {base} (last {RECENT_BRANCH_DAYS} days)")
    if not branches:
        print("None.")
    for ref, when, subject in branches:
        ahead = git("rev-list", "--count", f"{base_ref}..{ref}").strip()
        print(f"- {ref.removeprefix('origin/')}: {ahead} commit(s), last {when} UTC: {subject}")
    if branches:
        print("  A branch that stays here after its checks ran needs attention: usually a conflict. "
              "Its owner runs coord.py sync and pushes again.")

    # 4. Cross-review queue
    index_text = show(base_ref, "runs/index.json")
    runs = json.loads(index_text)["runs"] if index_text else []
    reviews: dict[str, list[dict]] = {}
    for path in ls(base_ref, "runs"):
        parts = path.split("/")
        if len(parts) == 4 and parts[2] == "reviews" and path.endswith(".md"):
            reviews.setdefault(parts[1], []).append(front_matter(show(base_ref, path) or ""))
    print("\n## Runs waiting for a cross-review (runs that record their agent)")
    waiting = 0
    for r in runs:
        author = r.get("agent")
        if not author:
            continue
        done = [v for v in reviews.get(r["id"], []) if v.get("reviewer") != author and v.get("verdict") != "pending"]
        disputed = [v for v in done if v.get("verdict") in ("disputed", "not-reproduced") and not v.get("answered")]
        if done and not disputed:
            continue
        waiting += 1
        state = "DISPUTED: " + ", ".join(f"{v.get('reviewer')} ({v.get('verdict')})" for v in disputed) if disputed \
            else "no review yet"
        hint = "  <- you can review this" if me and me != author and not disputed else ""
        hint = "  <- answer the review" if disputed and me == author else hint
        print(f"- {r['id']} by {author} ({r['verdict']}): {state}{hint}")
    if not waiting:
        print("None.")

    if me:
        mine = [s for s, c in claims.items() if c.get("agent") == me]
        print(f"\nYour claims: {', '.join(mine) if mine else 'none'}.")


def cmd_sync(args) -> None:
    if not driver_configured():
        configure_driver()
    base = base_branch()
    branch = current_branch()
    if branch == "HEAD":
        raise Fail("You are not on a branch. Switch to your agent branch first.")
    require_clean()
    fetch()
    if branch == base:
        git("merge", "--ff-only", f"origin/{base}")
        print(f"{base} is up to date. Start work with: python scripts/coord.py claim <slug> ...")
        return
    targets = []
    if ref_exists(f"origin/{branch}") and not is_ancestor(f"origin/{branch}", "HEAD"):
        targets.append(f"origin/{branch}")  # commits added on origin, e.g. by the auto-merge workflow
    targets.append(f"origin/{base}")
    for ref in targets:
        if is_ancestor(ref, "HEAD"):
            continue
        res = run("git", "merge", "--no-edit", ref, check=False)
        if res.returncode != 0:
            conflicted = git("diff", "--name-only", "--diff-filter=U").split()
            print(res.stdout + res.stderr)
            raise Fail(
                f"Merging {ref} left conflicts in: {', '.join(conflicted) or '(see above)'}\n"
                "The generated tables and text that both sides only added were merged automatically.\n"
                "What is left is text both agents changed. Keep both agents' content, then:\n"
                "  python scripts/build_progress.py\n"
                "  git add -A && git commit --no-edit\n"
                "  python scripts/coord.py sync")
        print(f"Merged {ref}.")
    if regenerate() and commit([*GENERATED, SKILLS_MIRROR], f"Regenerate progress views after syncing with {base}"):
        print("Regenerated the progress views and committed them.")
    print(f"{branch} is up to date with {base}.")


def cmd_claim(args) -> None:
    me = agent_name(args)
    slug = args.slug
    if not NAME_RE.match(slug):
        raise Fail("The slug must be lowercase letters, digits and hyphens, for example rolling-rank-reuse.")
    fetch()
    base = base_branch()
    base_ref = f"origin/{base}"
    branch = f"agent/{me}/{slug}"
    existing = claims_at(base_ref).get(slug) or pending_claims(base_ref, skip_ref=f"origin/{branch}").get(slug)
    previous = None
    if existing and existing.get("agent") != me:
        if not (args.takeover and is_stale(existing) and "pending_on" not in existing):
            raise Fail(f"'{slug}' is already claimed by {existing.get('agent')} "
                       f"(updated {age(existing.get('updated', ''))}"
                       + (f", on {existing['pending_on']}" if "pending_on" in existing else "") + ").\n"
                       f"Pick another line, or coordinate with that agent. A claim with no update for "
                       f"{STALE_HOURS} h can be taken over with --takeover.")
        previous = f"{existing.get('agent')} (claimed {existing.get('claimed')}, last update {existing.get('updated')})"

    if current_branch() != branch:
        require_clean()
        if ref_exists(branch):
            git("switch", branch)
        elif ref_exists(f"origin/{branch}"):
            git("switch", "-c", branch, "--track", f"origin/{branch}")
        else:
            git("switch", "--no-track", "-c", branch, base_ref)
        print(f"On branch {branch}.")

    path = ROOT / claim_path(slug)
    old = front_matter(path.read_text(encoding="utf-8")) if path.exists() else {}
    stamp = now()
    data = {
        "title": args.title or old.get("title") or slug,
        "agent": me,
        "model": args.model or old.get("model") or "not captured",
        "host": args.host or old.get("host") or "not captured",
        "branch": branch,
        "claimed": (old.get("claimed") if old.get("agent") == me else None) or stamp,
        "updated": stamp,
    }
    if args.idea or old.get("idea"):
        data["idea"] = args.idea or old["idea"]
    touches = args.touches or old.get("touches") or []
    if touches:
        data["touches"] = touches if isinstance(touches, list) else [touches]
    if previous:
        data["previous"] = previous
    body = (args.plan or "Hypothesis, the cheap kill test and what would make me drop this line.")
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or previous:
        path.write_text(f"{render_front_matter(data)}\n\n# {data['title']}\n\n{body}\n", encoding="utf-8", newline="\n")
    else:
        text = path.read_text(encoding="utf-8")
        rest = text.split("---", 2)[2] if text.startswith("---") else "\n" + text
        path.write_text(render_front_matter(data) + rest, encoding="utf-8", newline="\n")
    commit([claim_path(slug)], f"{'Take over' if previous else 'Claim'} {slug}")
    print(f"Claimed '{slug}' as {me}.")
    if args.push:
        git("push", "-u", "origin", branch)
        print(f"Pushed {branch}. The auto-merge publishes the claim on {base} in a few minutes.")
    else:
        print(f"Publish it now so the other agents see it:  git push -u origin {branch}")


def _own_claim(args) -> tuple[str, Path, dict]:
    me = agent_name(args)
    path = ROOT / claim_path(args.slug)
    if not path.exists():
        raise Fail(f"No claim file {claim_path(args.slug)} on this branch. Run coord.py sync first?")
    data = front_matter(path.read_text(encoding="utf-8"))
    if data.get("agent") != me:
        raise Fail(f"'{args.slug}' is held by {data.get('agent')}, not by {me}.")
    return me, path, data


def cmd_heartbeat(args) -> None:
    _, path, data = _own_claim(args)
    text = path.read_text(encoding="utf-8")
    text = re.sub(r"^updated: .*$", f"updated: {now()}", text, count=1, flags=re.M)
    if args.note:
        text = text.rstrip("\n") + f"\n\n- {now()} UTC: {args.note}\n"
    path.write_text(text, encoding="utf-8", newline="\n")
    commit([claim_path(args.slug)], f"Heartbeat {args.slug}" + (f": {args.note}" if args.note else ""))
    print(f"Refreshed '{args.slug}'. Push your branch so the others see it.")


def cmd_release(args) -> None:
    _own_claim(args)
    git("rm", "--quiet", claim_path(args.slug))
    git("commit", "-m", f"Release {args.slug}" + (f": {args.note}" if args.note else ""))
    print(f"Released '{args.slug}'. Push your branch so the others see it.")


def cmd_review(args) -> None:
    me = agent_name(args)
    readme = ROOT / "runs" / args.run / "README.md"
    if not readme.exists():
        raise Fail(f"runs/{args.run}/README.md not found. Run coord.py sync to get the latest runs.")
    meta = front_matter(readme.read_text(encoding="utf-8"))
    if meta.get("agent") == me:
        raise Fail("Review runs by another agent. Your own runs are reviewed by them.")
    day = now()[:10]
    path = ROOT / "runs" / args.run / "reviews" / f"{day}-{me}.md"
    if path.exists():
        raise Fail(f"{path.relative_to(ROOT).as_posix()} already exists.")
    data = {"run": args.run, "reviewer": me, "model": args.model or "not captured",
            "host": args.host or "none (desk review)", "date": now(), "verdict": "pending"}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        f"{render_front_matter(data)}\n\n# Review of {meta.get('title', args.run)}\n\n"
        "<!-- verdict: confirmed | concerns | disputed | reproduced | not-reproduced -->\n\n"
        "## What I checked\n\n## Findings\n\n## Suggested follow-up\n",
        encoding="utf-8", newline="\n")
    print(f"Created {path.relative_to(ROOT).as_posix()}. Fill it in, set the verdict, commit and push.")


def cmd_check(args) -> None:
    errors = []
    for path in sorted((ROOT / CLAIMS).glob("*.md")):
        if path.name == "README.md":
            continue
        rel = path.relative_to(ROOT).as_posix()
        data = front_matter(path.read_text(encoding="utf-8"))
        if not data:
            errors.append(f"{rel}: missing front matter")
            continue
        errors += [f"{rel}: missing '{k}'" for k in CLAIM_REQUIRED if not data.get(k)]
        unknown = set(data) - set(CLAIM_REQUIRED) - set(CLAIM_OPTIONAL)
        if unknown:
            errors.append(f"{rel}: unknown keys {sorted(unknown)}")
        if not NAME_RE.match(path.stem):
            errors.append(f"{rel}: the file name must be a lowercase slug")
        if data.get("agent") and not NAME_RE.match(str(data["agent"])):
            errors.append(f"{rel}: agent must be lowercase letters, digits and hyphens")
        if data.get("branch") and data.get("agent") and data["branch"] != f"agent/{data['agent']}/{path.stem}":
            errors.append(f"{rel}: branch must be agent/{data['agent']}/{path.stem}")
        for key in ("claimed", "updated"):
            if data.get(key) and not TIME_RE.match(str(data[key])):
                errors.append(f"{rel}: {key} must be 'YYYY-MM-DD HH:MM' (UTC)")
    for path in sorted(ROOT.glob("runs/*/reviews/*.md")):
        rel = path.relative_to(ROOT).as_posix()
        data = front_matter(path.read_text(encoding="utf-8"))
        errors += [f"{rel}: missing '{k}'" for k in REVIEW_REQUIRED if not data.get(k)]
        unknown = set(data) - set(REVIEW_REQUIRED) - set(REVIEW_OPTIONAL)
        if unknown:
            errors.append(f"{rel}: unknown keys {sorted(unknown)}")
        if data.get("verdict") and data["verdict"] not in REVIEW_VERDICTS:
            errors.append(f"{rel}: verdict must be one of {', '.join(REVIEW_VERDICTS)}")
        if data.get("run") and data["run"] != path.parent.parent.name:
            errors.append(f"{rel}: run must be {path.parent.parent.name}")
    if errors:
        raise Fail("Invalid coordination files:\n  " + "\n  ".join(errors))
    print("Coordination files are valid.")


# --------------------------------------------------------------------------- merge driver


def _blank_block(text: str) -> str:
    pattern = re.compile(re.escape(bp.START) + r".*?" + re.escape(bp.END), re.S)
    return pattern.sub(lambda _: f"{bp.START}\n{bp.END}", text, count=1)


def _keep_both_insertions(merged: str) -> tuple[str, int]:
    """Resolve diff3 conflict hunks whose base side is empty: both agents only added text at the
    same place (a new paragraph, a new table row). Keep both additions, ours first. Hunks that
    change existing text stay as conflicts. Returns the text and the number of conflicts left."""
    out, left, i = [], 0, 0
    lines = merged.splitlines(keepends=True)
    while i < len(lines):
        if not lines[i].startswith("<<<<<<< "):
            out.append(lines[i])
            i += 1
            continue
        try:
            mid = next(j for j in range(i + 1, len(lines)) if lines[j].startswith("||||||| "))
            sep = next(j for j in range(mid + 1, len(lines)) if lines[j].rstrip("\r\n") == "=======")
            end = next(j for j in range(sep + 1, len(lines)) if lines[j].startswith(">>>>>>> "))
        except StopIteration:
            out.extend(lines[i:])
            return "".join(out), left + 1
        ours, base, theirs = lines[i + 1:mid], lines[mid + 1:sep], lines[sep + 1:end]
        if any(x.strip() for x in base):
            out.extend(lines[i:end + 1])
            left += 1
        else:
            if ours and theirs and ours[-1].strip() and theirs[0].strip() and not ours[-1].lstrip().startswith("|"):
                ours = ours + ["\n"]  # keep paragraphs apart; table rows stay contiguous
            out.extend(ours + theirs)
        i = end + 1
    return "".join(out), left


def cmd_merge_driver(args) -> int:
    """git merge driver for the shared progress files (see .gitattributes).

    runs/index.json: keep ours; it is rebuilt from runs/*/README.md after the merge.
    Markdown files: empty the generated block on all three sides, align the 'Last updated' date
    to the latest one, do a three-way text merge, and keep both sides where both agents only
    added text at the same place. Edits of the same existing text remain conflicts. The
    generated block is refilled by build_progress.py.
    """
    path = args.path.replace("\\", "/")
    if path.endswith("runs/index.json"):
        return 0
    files = [Path(args.base), Path(args.ours), Path(args.theirs)]
    texts = [_blank_block(f.read_text(encoding="utf-8")) for f in files]
    dates = [m.group(2) for t in texts for m in UPDATED_RE.finditer(t) if DATE_ONLY_RE.match(m.group(2))]
    if dates:
        latest = max(dates)
        texts = [UPDATED_RE.sub(lambda m: f"{m.group(1)}{latest}{m.group(3)}", t) for t in texts]
    for f, t in zip(files, texts):
        f.write_text(t, encoding="utf-8", newline="\n")
    res = run("git", "merge-file", "-p", "--diff3", "-L", "ours", "-L", "base", "-L", "theirs",
              str(files[1]), str(files[0]), str(files[2]), check=False)
    if res.returncode < 0 or res.returncode > 127:
        return 1
    merged, left = _keep_both_insertions(res.stdout)
    files[1].write_text(merged, encoding="utf-8", newline="\n")
    return 0 if left == 0 else 1


# --------------------------------------------------------------------------- main


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("setup", help="register the merge driver and your agent name")
    p.add_argument("--agent", help="short lowercase name, for example claude or codex")
    p.set_defaults(func=cmd_setup)

    p = sub.add_parser("status", help="claims, unmerged agent branches, new runs and the review queue")
    p.add_argument("--hook", action="store_true", help="never fail (for session-start hooks)")
    p.set_defaults(func=cmd_status)

    p = sub.add_parser("sync", help="merge the latest main into your branch and regenerate the views")
    p.set_defaults(func=cmd_sync)

    p = sub.add_parser("claim", help="reserve a line of work on agent/<agent>/<slug>")
    p.add_argument("slug")
    p.add_argument("--title")
    p.add_argument("--agent")
    p.add_argument("--model", help="exact model identifier and settings, if known")
    p.add_argument("--host", help="host id from notes/hardware.md where you will measure")
    p.add_argument("--idea", help="the idea in notes/ideas.md, for example '17. Write watch'")
    p.add_argument("--touches", nargs="*", help="shared paths you expect to change besides your run folder")
    p.add_argument("--plan", help="one paragraph: hypothesis and kill test")
    p.add_argument("--takeover", action="store_true", help=f"take over a claim idle for more than {STALE_HOURS} h")
    p.add_argument("--push", action="store_true", help="push the branch right away")
    p.set_defaults(func=cmd_claim)

    for name, func, text in (("heartbeat", cmd_heartbeat, "refresh a claim you hold"),
                             ("release", cmd_release, "end a claim you hold")):
        p = sub.add_parser(name, help=text)
        p.add_argument("slug")
        p.add_argument("--agent")
        p.add_argument("--note")
        p.set_defaults(func=func)

    p = sub.add_parser("review", help="start a cross-review of another agent's run")
    p.add_argument("run", help="run folder name, for example 2026-12-16-rolling-rank-reuse")
    p.add_argument("--agent")
    p.add_argument("--model")
    p.add_argument("--host", help="host id if you re-ran it; omit for a desk review")
    p.set_defaults(func=cmd_review)

    p = sub.add_parser("check", help="validate claim and review files")
    p.set_defaults(func=cmd_check)

    p = sub.add_parser("merge-driver", help=argparse.SUPPRESS)
    p.add_argument("base")
    p.add_argument("ours")
    p.add_argument("theirs")
    p.add_argument("path")
    p.set_defaults(func=cmd_merge_driver)

    args = parser.parse_args()
    try:
        return args.func(args) or 0
    except Fail as exc:
        print(str(exc), file=sys.stderr)
        return 0 if getattr(args, "hook", False) else 1
    except Exception as exc:  # noqa: BLE001
        if getattr(args, "hook", False):
            print(f"coord.py status failed: {exc}", file=sys.stderr)
            return 0
        raise


if __name__ == "__main__":
    sys.exit(main())
