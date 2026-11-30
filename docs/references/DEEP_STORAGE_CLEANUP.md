# Deep GitHub storage cleanup

Open Actions → Deep GitHub storage cleanup → Run workflow (main).

- First run with dry_run checked to inventory without deleting anything.
- Uncheck dry_run to apply. keep_latest_build defaults to false (all completed run history, including downloadable CI EXEs, may be removed). Select it to retain the newest usable unified main build.
- delete_caches removes caches when no other run is active. Re-run after other jobs finish if needed.
- disable_obsolete_workflows disables old registrations whose YAML is absent from main; existing build definitions are retained. GitHub has no API to delete the registered workflow itself. Removing a YAML file is a source change, not storage cleanup.
- The branch job keeps main, protected branches, open/draft PR heads and bases, and unproven work. It only deletes a closed local PR's exact tip or an ancestor of main.
- Runs, logs, associated artifacts and caches are repository-scoped. No releases, release assets, tags or Git history are modified. The current cleanup run and any unfinished run remain. API quotas and batch limits can require additional manual runs. Existing scheduled maintenance continues; job concurrency groups are shared.
- Storage billing may update later; this is not account-wide cleanup or Git history rewriting.
