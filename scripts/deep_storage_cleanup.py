#!/usr/bin/env python3
"""Manual repository-scoped storage purge; dry-run unless explicitly disabled.

No active runs, release assets, Git tags, current workflow YAML or open-PR refs
are deleted. Snapshot pagination before mutation avoids skipped pages.
"""
import os
import re
import sys
from pathlib import Path
from urllib.parse import quote

from prune_actions_history import GitHub, RateLimitPause, find_last_usable_build
from prune_stale_branches import protected_pr_branches, paginated, plan_deletions

MAX_PAGES = 100
MAX_WRITES = 1500
ROOT = Path(__file__).resolve().parents[1]


def flag(name, default):
    value = os.getenv(name, str(default).lower()).lower()
    if value not in ("true", "false"):
        raise ValueError(f"Invalid boolean {name}")
    return value == "true"


def inventory(api, endpoint, key):
    """Unfiltered list, with complete bounded pagination before any writes."""
    found = {}
    for page in range(1, MAX_PAGES + 1):
        sep = "&" if "?" in endpoint else "?"
        result = api.get(f"{endpoint}{sep}per_page=100&page={page}")
        rows = result.get(key) if isinstance(result, dict) else None
        if not isinstance(rows, list):
            raise RuntimeError(f"Invalid inventory: {endpoint}")
        for row in rows:
            ident = row.get("id")
            if not isinstance(ident, int) or ident <= 0:
                raise RuntimeError(f"Invalid id: {endpoint}")
            found[ident] = row
        if len(rows) < 100:
            return list(found.values())
    raise RuntimeError(f"Inventory safety limit reached: {endpoint}")


def verify_repo(api):
    info = api.get("")
    if info.get("full_name", "").lower() != api.repo.lower() or info.get("default_branch") != "main":
        raise RuntimeError("Repository identity/default branch mismatch")


def action_plan(runs, artifacts, caches, workflows, current, keep, delete_caches, disable, existing):
    active = {r["id"] for r in runs if r.get("status") != "completed"}
    removable = {r["id"] for r in runs if r.get("status") == "completed" and r["id"] not in (current, keep)}
    # Deleting a run also removes all its artifacts and logs. Explicitly delete
    # only expired orphan artifacts; unknown/noncompleted parents are protected.
    orphan = [a for a in artifacts if a.get("expired") is True
              and (a.get("workflow_run") or {}).get("id") not in active | removable | {current, keep}
              and (a.get("workflow_run") or {}).get("id") is not None
              and (a.get("workflow_run") or {}).get("id") not in {r["id"] for r in runs}]
    # The current cleaner is always active. Avoid removing build handoff caches
    # while any OTHER run is in progress or queued.
    cache_plan = caches if delete_caches and not (active - {current}) else []
    obsolete = [w for w in workflows if disable and w.get("state") == "active"
                and isinstance(w.get("path"), str)
                and w["path"].startswith(".github/workflows/")
                and w["path"] not in existing]
    return removable, orphan, cache_plan, obsolete, active


def cleanup_actions(api, dry_run, current, keep_latest, delete_caches, disable):
    verify_repo(api)
    runs = inventory(api, "/actions/runs", "workflow_runs")
    artifacts = inventory(api, "/actions/artifacts", "artifacts")
    caches = inventory(api, "/actions/caches", "actions_caches")
    workflows = inventory(api, "/actions/workflows", "workflows")
    # Use checked-out trusted main; verify it is still the default branch at
    # execution time. Only obsolete registrations are disabled, not YAML files.
    existing = {p.relative_to(ROOT).as_posix() for p in (ROOT / ".github/workflows").iterdir()
                if p.is_file()}
    keep = find_last_usable_build(api) if keep_latest else None
    ids, orphan, cache_plan, obsolete, active = action_plan(
        runs, artifacts, caches, workflows, current, keep, delete_caches, disable, existing)
    artifact_bytes = sum(int(a.get("size_in_bytes") or 0) for a in artifacts
                         if (a.get("workflow_run") or {}).get("id") in ids)
    cache_bytes = sum(int(c.get("size_in_bytes") or 0) for c in cache_plan)
    summary = (f"Completed runs: {len(ids)}; expired orphan artifacts: {len(orphan)}; "
               f"caches: {len(cache_plan)}; obsolete workflow registrations: {len(obsolete)}; "
               f"estimated artifact/cache bytes: {artifact_bytes + cache_bytes}; "
               f"active runs preserved: {len(active)}; retained build: {keep}")
    report(summary)
    for r in runs:
        if r["id"] in ids:
            print(f"RUN {r['id']} {r.get('name')} {r.get('head_branch')}")
    for w in obsolete:
        print(f"OBSOLETE WORKFLOW {w['id']} {w['path']}")
    if dry_run:
        report("DRY RUN — no changes")
        return
    writes = 0
    tasks = [("DELETE", f"/actions/runs/{rid}") for rid in sorted(ids)]
    tasks += [("DELETE", f"/actions/artifacts/{a['id']}") for a in orphan]
    tasks += [("DELETE", f"/actions/caches/{c['id']}") for c in cache_plan]
    tasks += [("PUT", f"/actions/workflows/{w['id']}/disable") for w in obsolete]
    for method, path in tasks:
        if writes >= MAX_WRITES:
            report("Batch limit reached; rerun manually to continue.")
            break
        # A completed run can be re-run after the inventory. Check again.
        if path.startswith("/actions/runs/"):
            try:
                latest = api.get(path)
            except RuntimeError as exc:
                if "HTTP 404:" in str(exc):
                    continue
                raise
            if latest.get("status") != "completed":
                continue
        if path.startswith("/actions/caches/"):
            # Recheck once before each deletion; don't disrupt a newly
            # scheduled build. New caches aren't part of this snapshot.
            live = api.get("/actions/runs?per_page=100").get("workflow_runs", [])
            if any(r["id"] != current and r.get("status") != "completed" for r in live):
                report("Other run started; remaining caches preserved for a later pass.")
                continue
        if method == "PUT":
            # Never disable a workflow restored on main after checkout.
            # GitHub contents lookup uses current main, not the snapshot.
            w = next(w for w in obsolete if path == f"/actions/workflows/{w['id']}/disable")
            try:
                api.get("/contents/" + quote(w["path"], safe="/") + "?ref=main")
            except RuntimeError as exc:
                if "HTTP 404:" not in str(exc):
                    raise
            else:
                continue
        api.request(method, path)
        writes += 1
        print(f"{method} {path}", flush=True)
    report(f"Successful API operations: {writes}; current run remains visible.")


def cleanup_branches(api, dry_run):
    # Existing branch planner expects repository rather than repo attribute.
    api.repository = api.repo
    verify_repo(api)
    branches = paginated(api, "/branches")
    keep = protected_pr_branches(api)
    candidates, _ = plan_deletions(branches, keep)
    closed = paginated(api, "/pulls?state=closed")
    # Require positive evidence: exact closed local PR tip or ancestor of main.
    # An unreviewed branch with new commits is not automatically obsolete.
    closed_tips = {(p.get("head") or {}).get("ref"): set() for p in closed
                   if ((p.get("head") or {}).get("repo") or {}).get("full_name", "").lower() == api.repo.lower()}
    for p in closed:
        head = p.get("head") or {}
        if ((head.get("repo") or {}).get("full_name", "").lower() == api.repo.lower()
                and head.get("ref") in closed_tips):
            closed_tips[head["ref"]].add(head.get("sha"))
    selected = []
    for name, sha in candidates:
        merged = False
        if sha not in closed_tips.get(name, set()):
            comparison = api.get("/compare/" + sha + "...main")
            merged = comparison.get("status") in ("identical", "ahead")
        if merged or sha in closed_tips.get(name, set()):
            selected.append((name, sha))
            print(f"OBSOLETE BRANCH {name} {sha}")
        else:
            print(f"KEEP unproven branch {name}")
    report(f"Obsolete branches: {len(selected)}; open-PR/default/protected branches preserved.")
    if dry_run:
        report("DRY RUN — no changes")
        return
    for name, sha in selected[:300]:
        if name in protected_pr_branches(api):
            continue
        # Recheck exact head before delete; REST deletion is not atomic CAS.
        try:
            latest = api.get("/branches/" + quote(name, safe=""))
        except RuntimeError as exc:
            if "HTTP 404:" in str(exc):
                continue
            raise
        if latest.get("protected") or latest.get("name") != name or (latest.get("commit") or {}).get("sha") != sha:
            continue
        api.delete("/git/refs/heads/" + quote(name, safe="/"))
        print(f"DELETED BRANCH {name}", flush=True)
    if len(selected) > 300:
        report("Branch batch limit reached; rerun manually.")


def report(message):
    print(message, flush=True)
    if os.getenv("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(message + "\n\n")


def main():
    if os.environ.get("GITHUB_REF") != "refs/heads/main":
        raise RuntimeError("Manual cleanup must run on main")
    api = GitHub(os.environ["GITHUB_REPOSITORY"], os.environ["GH_TOKEN"])
    dry = flag("DRY_RUN", True)
    if sys.argv[1:] == ["actions"]:
        cleanup_actions(api, dry, int(os.environ["GITHUB_RUN_ID"]),
                        flag("KEEP_LATEST_BUILD", False), flag("DELETE_CACHES", True),
                        flag("DISABLE_OBSOLETE_WORKFLOWS", True))
    elif sys.argv[1:] == ["branches"]:
        cleanup_branches(api, dry)
    else:
        raise ValueError("Expected actions or branches")


if __name__ == "__main__":
    try:
        main()
    except RateLimitPause as exc:
        report(f"API quota reached; partial batch only, rerun manually: {exc}")
        sys.exit(1)
