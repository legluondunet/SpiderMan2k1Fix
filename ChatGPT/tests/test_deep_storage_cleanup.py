"""Offline safety tests for the manually dispatched deep purge."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from deep_storage_cleanup import action_plan, flag, inventory


def test_plan_protects_active_runs_current_and_retained_build():
    runs = [{"id": 1, "status": "completed"}, {"id": 2, "status": "completed"},
            {"id": 3, "status": "in_progress"}, {"id": 4, "status": "queued"}]
    artifacts = [{"id": 10, "expired": True, "workflow_run": {"id": 99}},
                 {"id": 11, "expired": True, "workflow_run": {"id": 3}}]
    workflows = [{"id": 20, "state": "active", "path": ".github/workflows/build.yml"},
                 {"id": 21, "state": "active", "path": ".github/workflows/old.yml"}]
    ids, orphan, caches, obsolete, active = action_plan(
        runs, artifacts, [{"id": 8}], workflows, 3, 2, True, True,
        {".github/workflows/build.yml"})
    assert ids == {1}
    assert [a["id"] for a in orphan] == [10]
    assert caches == []
    assert [w["id"] for w in obsolete] == [21]
    assert active == {3, 4}


def test_full_purge_when_only_cleaner_active():
    ids, _, caches, obsolete, _ = action_plan(
        [{"id": 1, "status": "completed"}, {"id": 2, "status": "in_progress"}],
        [], [{"id": 7}], [], 2, None, True, False, set())
    assert ids == {1}
    assert caches == [{"id": 7}]
    assert obsolete == []


def test_inventory_reads_every_page_without_deletion():
    class Fake:
        def get(self, path):
            page = int(path.split("page=")[-1])
            return {"runs": [{"id": x} for x in (range(1, 101) if page == 1 else [101])]}
    assert len(inventory(Fake(), "/actions/runs", "runs")) == 101


def test_dry_run_default_and_boolean_validation(monkeypatch):
    monkeypatch.delenv("DRY_RUN", raising=False)
    assert flag("DRY_RUN", True)
    monkeypatch.setenv("DRY_RUN", "false")
    assert not flag("DRY_RUN", True)


def test_repository_root_endpoint_is_allowed(monkeypatch):
    import prune_actions_history as p
    class Response:
        headers = {}
        def __enter__(self): return self
        def __exit__(self, *args): return False
        def read(self): return b'{"default_branch":"main"}'
    def fake(req, timeout):
        assert req.full_url == "https://api.github.com/repos/owner/repo"
        return Response()
    monkeypatch.setattr(p, "urlopen", fake)
    assert p.GitHub("owner/repo", "test-token").get("") == {"default_branch":"main"}
