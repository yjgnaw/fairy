# Pipeline Stats Schema (`--stats-json`)

This document describes machine-readable stats emitted by:

- `backfill_results.py --stats-json`
- `bridge_selfplay.py --stats-json`
- `run_selfplay_pipeline.py --stats-json`

Canonical JSON Schema file:

- `tools/train/bullet/stats-schema.json`

## Versioning

Current schema version: `1`.

Consumers should tolerate extra fields for forward compatibility.

## `backfill_results.py` stats object

```json
{
  "read": 0,
  "kept": 0,
  "updated": 0,
  "missing_game_id": 0,
  "missing_outcomes": 0,
  "invalid_json": 0,
  "dry_run": false,
  "output": "path-or-null"
}
```

Field meanings:

- `read`: non-empty lines read from input file
- `kept`: records that were valid JSON and carried forward
- `updated`: records whose `result` was replaced from results map
- `missing_game_id`: records without a string `game_id`
- `missing_outcomes`: records with `game_id` not found in results map
- `invalid_json`: malformed JSON lines skipped
- `dry_run`: whether run used `--dry-run`
- `output`: final output path, or `null` in dry-run

## `bridge_selfplay.py` stats object

```json
{
  "read": 0,
  "kept": 0,
  "skipped": 0,
  "invalid_json": 0,
  "invalid_fields": 0,
  "low_policy_mass": 0,
  "dry_run": false,
  "bullet_output": "path-or-null",
  "policy_output": "path-or-null"
}
```

Field meanings:

- `read`: non-empty lines read from input file
- `kept`: records accepted and emitted
- `skipped`: total skipped (`invalid_json + invalid_fields + low_policy_mass`)
- `invalid_json`: malformed JSON lines
- `invalid_fields`: missing/invalid `fen`, `score_cp`, or `result`
- `low_policy_mass`: policy mass below threshold after filtering
- `dry_run`: whether run used `--dry-run`
- `bullet_output`: output file path, or `null` in dry-run
- `policy_output`: output file path, or `null` in dry-run

## `run_selfplay_pipeline.py` aggregate object

```json
{
  "schema_version": 1,
  "input": "...",
  "results": "... or null",
  "dry_run": false,
  "bullet_output": "... or null",
  "policy_output": "... or null",
  "backfill_stats": { "...": "..." },
  "bridge_stats": { "...": "..." }
}
```

Field meanings:

- `schema_version`: aggregate schema version (currently `1`)
- `input`: resolved input path
- `results`: resolved results path when provided; otherwise `null`
- `dry_run`: whether orchestration ran with `--dry-run`
- `bullet_output`: final bullet output path or `null` in dry-run
- `policy_output`: final policy output path or `null` in dry-run
- `backfill_stats`: nested backfill stats object, or `null` when no backfill step
- `bridge_stats`: nested bridge stats object, if available

## Stability notes

- Numeric counters are non-negative integers.
- Additional keys may be added in future versions.
- Existing keys will keep semantics unless `schema_version` changes.
