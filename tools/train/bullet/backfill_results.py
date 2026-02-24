from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any, Dict, Optional


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Backfill provisional self-play result labels using final game outcomes."
        )
    )
    parser.add_argument(
        "--input",
        required=True,
        help="Input self-play JSONL (typically from engine logger)",
    )
    parser.add_argument(
        "--results",
        required=True,
        help=(
            "JSONL mapping of game outcomes: each line must include game_id and result (0.0/0.5/1.0)"
        ),
    )
    parser.add_argument(
        "--output",
        required=True,
        help="Output JSONL with updated result labels",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail if a record has game_id with no matching final result",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Compute and print stats without writing output file",
    )
    parser.add_argument(
        "--stats-json",
        help="Optional path to write machine-readable stats JSON",
    )
    return parser.parse_args()


def _safe_float(x: Any) -> Optional[float]:
    try:
        return float(x)
    except (TypeError, ValueError):
        return None


def load_results_map(path: Path) -> Dict[str, float]:
    out: Dict[str, float] = {}
    with path.open("r", encoding="utf-8") as fin:
        for line in fin:
            line = line.strip()
            if not line:
                continue
            obj = json.loads(line)
            gid = obj.get("game_id")
            res = _safe_float(obj.get("result"))
            if not isinstance(gid, str):
                continue
            if res not in (0.0, 0.5, 1.0):
                continue
            out[gid] = float(res)
    return out


def main() -> None:
    args = parse_args()

    in_path = Path(args.input)
    res_path = Path(args.results)
    out_path = Path(args.output)

    if not args.dry_run:
        out_path.parent.mkdir(parents=True, exist_ok=True)

    results = load_results_map(res_path)

    read_records = 0
    kept = 0
    updated = 0
    missing_outcomes = 0
    missing_game_id = 0
    invalid_json = 0

    with in_path.open("r", encoding="utf-8") as fin:
        fout = None
        if not args.dry_run:
            fout = out_path.open("w", encoding="utf-8")

        for line in fin:
            raw = line.strip()
            if not raw:
                continue

            read_records += 1

            try:
                obj = json.loads(raw)
            except json.JSONDecodeError:
                invalid_json += 1
                continue

            gid = obj.get("game_id")

            if isinstance(gid, str) and gid in results:
                obj["result"] = results[gid]
                updated += 1
            elif isinstance(gid, str):
                missing_outcomes += 1
                if args.strict:
                    raise ValueError(f"Missing final result for game_id={gid}")
            else:
                missing_game_id += 1

            if fout is not None:
                fout.write(json.dumps(obj, separators=(",", ":")) + "\n")
            kept += 1

        if fout is not None:
            fout.close()

    if args.dry_run:
        print("[backfill] dry-run enabled: no output file written")

    print(
        f"[backfill] read={read_records} kept={kept} updated={updated} "
        f"missing_game_id={missing_game_id} missing_outcomes={missing_outcomes} invalid_json={invalid_json}"
    )

    if not args.dry_run:
        print(f"[backfill] output={out_path}")

    stats = {
        "read": read_records,
        "kept": kept,
        "updated": updated,
        "missing_game_id": missing_game_id,
        "missing_outcomes": missing_outcomes,
        "invalid_json": invalid_json,
        "dry_run": args.dry_run,
        "output": None if args.dry_run else str(out_path),
    }
    if args.stats_json:
        stats_path = Path(args.stats_json)
        stats_path.parent.mkdir(parents=True, exist_ok=True)
        stats_path.write_text(
            json.dumps(stats, separators=(",", ":"), indent=2), encoding="utf-8"
        )
        print(f"[backfill] stats_json={stats_path}")


if __name__ == "__main__":
    main()
