from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Validate pipeline stats JSON shape without external dependencies."
    )
    parser.add_argument("--input", required=True, help="Path to stats JSON file")
    return parser.parse_args()


def require_key(obj: dict[str, Any], key: str) -> None:
    if key not in obj:
        raise ValueError(f"Missing required key: {key}")


def require_nonneg_int(obj: dict[str, Any], key: str) -> None:
    require_key(obj, key)
    value = obj[key]
    if not isinstance(value, int) or value < 0:
        raise ValueError(f"Key {key} must be a non-negative integer")


def require_str_or_none(obj: dict[str, Any], key: str) -> None:
    require_key(obj, key)
    value = obj[key]
    if value is not None and not isinstance(value, str):
        raise ValueError(f"Key {key} must be string or null")


def validate_backfill(stats: dict[str, Any]) -> None:
    require_nonneg_int(stats, "read")
    require_nonneg_int(stats, "kept")
    require_nonneg_int(stats, "updated")
    require_nonneg_int(stats, "missing_game_id")
    require_nonneg_int(stats, "missing_outcomes")
    require_nonneg_int(stats, "invalid_json")

    require_key(stats, "dry_run")
    if not isinstance(stats["dry_run"], bool):
        raise ValueError("backfill dry_run must be bool")

    require_str_or_none(stats, "output")


def validate_bridge(stats: dict[str, Any]) -> None:
    require_nonneg_int(stats, "read")
    require_nonneg_int(stats, "kept")
    require_nonneg_int(stats, "skipped")
    require_nonneg_int(stats, "invalid_json")
    require_nonneg_int(stats, "invalid_fields")
    require_nonneg_int(stats, "low_policy_mass")

    require_key(stats, "dry_run")
    if not isinstance(stats["dry_run"], bool):
        raise ValueError("bridge dry_run must be bool")

    require_str_or_none(stats, "bullet_output")
    require_str_or_none(stats, "policy_output")


def validate_pipeline(root: dict[str, Any]) -> None:
    require_key(root, "schema_version")
    if root["schema_version"] != 1:
        raise ValueError("schema_version must be 1")

    require_key(root, "input")
    if not isinstance(root["input"], str):
        raise ValueError("input must be string")

    require_str_or_none(root, "results")

    require_key(root, "dry_run")
    if not isinstance(root["dry_run"], bool):
        raise ValueError("dry_run must be bool")

    require_str_or_none(root, "bullet_output")
    require_str_or_none(root, "policy_output")

    require_key(root, "backfill_stats")
    if root["backfill_stats"] is not None:
        if not isinstance(root["backfill_stats"], dict):
            raise ValueError("backfill_stats must be object or null")
        validate_backfill(root["backfill_stats"])

    require_key(root, "bridge_stats")
    if root["bridge_stats"] is not None:
        if not isinstance(root["bridge_stats"], dict):
            raise ValueError("bridge_stats must be object or null")
        validate_bridge(root["bridge_stats"])


def main() -> None:
    args = parse_args()
    path = Path(args.input)
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError("Top-level JSON must be an object")

    validate_pipeline(data)
    print(f"stats json valid: {path}")


if __name__ == "__main__":
    main()
